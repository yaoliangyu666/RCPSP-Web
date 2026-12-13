"""单用户登录：口令哈希、会话与登录失败限流。

密码只保存 scrypt 哈希（`rcpsp/auth.local.json`，已 gitignore，权限 0600）；
会话保存在服务进程内存里，重启后需要重新登录。

设置/重置账号：
    python -m rcpsp.auth set-password
"""
from __future__ import annotations

import argparse
import base64
import getpass
import hashlib
import hmac
import json
import os
import secrets
import threading
import time
from collections import deque
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
AUTH_FILE = ROOT / 'rcpsp' / 'auth.local.json'
SESSION_COOKIE = 'rcpsp_session'
SESSION_TTL = 12 * 3600          # 登录状态保持 12 小时
SCRYPT_N, SCRYPT_R, SCRYPT_P = 2 ** 15, 8, 1
MAX_FAILS_PER_IP = 5             # 同一 IP 10 分钟内最多失败 5 次
MAX_FAILS_GLOBAL = 30            # 整个服务 10 分钟内最多失败 30 次
FAIL_WINDOW = 10 * 60
FAIL_DELAY = 0.5                 # 失败后额外等待，拖慢暴力尝试


class RateLimited(Exception):
    """失败次数过多，暂时拒绝登录。"""

    def __init__(self, retry_after: float):
        super().__init__('尝试过于频繁，请稍后再试')
        self.retry_after = max(1, int(retry_after))


class AuthConfigError(RuntimeError):
    pass


def _b64(raw: bytes) -> str:
    return base64.urlsafe_b64encode(raw).decode('ascii').rstrip('=')


def _unb64(text: str) -> bytes:
    return base64.urlsafe_b64decode(text + '=' * (-len(text) % 4))


def hash_password(password: str, *, n: int = SCRYPT_N, r: int = SCRYPT_R, p: int = SCRYPT_P) -> str:
    """返回 `scrypt$n$r$p$salt$hash`，可安全写进配置文件。"""
    if not password:
        raise ValueError('密码不能为空')
    salt = secrets.token_bytes(16)
    digest = hashlib.scrypt(password.encode('utf-8'), salt=salt, n=n, r=r, p=p, dklen=32,
                            maxmem=128 * n * r * 2 + 16 * 1024 * 1024)
    return f'scrypt${n}${r}${p}${_b64(salt)}${_b64(digest)}'


def verify_password(password: str, encoded: str) -> bool:
    try:
        scheme, n, r, p, salt, digest = encoded.split('$')
        if scheme != 'scrypt':
            return False
        n, r, p = int(n), int(r), int(p)
        if not (2 ** 10 <= n <= 2 ** 20 and 1 <= r <= 16 and 1 <= p <= 8):
            return False
        expected = _unb64(digest)
        actual = hashlib.scrypt(password.encode('utf-8'), salt=_unb64(salt), n=n, r=r, p=p,
                                dklen=len(expected), maxmem=128 * n * r * 2 + 16 * 1024 * 1024)
    except (ValueError, TypeError):
        return False
    return hmac.compare_digest(actual, expected)


def config_path(path=None) -> Path:
    return Path(path or os.environ.get('RCPSP_AUTH_FILE') or AUTH_FILE)


def load_settings(path=None) -> dict | None:
    """读取账号配置；文件不存在返回 None，格式错误抛 AuthConfigError。"""
    target = config_path(path)
    try:
        data = json.loads(target.read_text(encoding='utf-8'))
    except FileNotFoundError:
        return None
    except (OSError, ValueError) as exc:
        raise AuthConfigError(f'登录配置无法读取：{target}（{exc}）') from exc
    if not isinstance(data, dict):
        raise AuthConfigError(f'登录配置 {target} 必须是 JSON 对象')
    username = str(data.get('username') or '').strip()
    password = str(data.get('password') or '')
    if not username or not password.startswith('scrypt$'):
        raise AuthConfigError(f'登录配置缺少用户名或密码哈希：{target}')
    return dict(username=username, password=password, path=str(target))


def save_settings(username: str, password: str, path=None) -> Path:
    """写入账号配置：先写临时文件再原子替换，POSIX 下权限 0600。"""
    target = config_path(path)
    target.parent.mkdir(parents=True, exist_ok=True)
    payload = dict(username=username, password=hash_password(password))
    tmp = target.with_name(target.name + '.tmp')
    tmp.write_text(json.dumps(payload, ensure_ascii=False, indent=2) + '\n', encoding='utf-8')
    try:
        os.chmod(tmp, 0o600)
    except OSError:
        pass
    os.replace(tmp, target)
    return target


class AuthManager:
    """会话与失败计数都只在内存里；线程安全。"""

    def __init__(self, settings: dict):
        self.username = settings['username']
        self.password = settings['password']
        self._sessions: dict[str, tuple[str, float]] = {}
        self._fails: dict[str, deque] = {}
        self._global_fails: deque = deque()
        self._lock = threading.Lock()

    @staticmethod
    def _session_key(token: str) -> str:
        return hashlib.sha256(token.encode('utf-8')).hexdigest()

    def _prune(self, now: float) -> None:
        for ip in list(self._fails):
            window = self._fails[ip]
            while window and window[0] < now - FAIL_WINDOW:
                window.popleft()
            if not window:
                del self._fails[ip]
        while self._global_fails and self._global_fails[0] < now - FAIL_WINDOW:
            self._global_fails.popleft()
        for key, (_, expires) in list(self._sessions.items()):
            if expires <= now:
                del self._sessions[key]

    def retry_after(self, ip: str) -> int:
        """还在锁定期时返回剩余秒数，否则 0。"""
        now = time.time()
        with self._lock:
            self._prune(now)
            window = self._fails.get(ip) or deque()
            limited = len(window) >= MAX_FAILS_PER_IP or len(self._global_fails) >= MAX_FAILS_GLOBAL
            if not limited:
                return 0
            stamps = window if len(window) >= MAX_FAILS_PER_IP else self._global_fails
            return max(1, int(stamps[0] + FAIL_WINDOW - now) + 1)

    def authenticate(self, username: str, password: str, ip: str = '') -> bool:
        wait = self.retry_after(ip)
        if wait:
            raise RateLimited(wait)
        password_ok = verify_password(password, self.password)
        user_ok = hmac.compare_digest(username.encode('utf-8'), self.username.encode('utf-8'))
        ok = password_ok and user_ok
        now = time.time()
        with self._lock:
            if ok:
                self._fails.pop(ip, None)
            else:
                self._fails.setdefault(ip, deque()).append(now)
                self._global_fails.append(now)
                self._prune(now)
        return ok

    def create_session(self) -> str:
        token = secrets.token_urlsafe(32)
        now = time.time()
        with self._lock:
            self._prune(now)
            self._sessions[self._session_key(token)] = (self.username, now + SESSION_TTL)
        return token

    def session_user(self, token: str) -> str | None:
        if not token:
            return None
        now = time.time()
        key = self._session_key(token)
        with self._lock:
            item = self._sessions.get(key)
            if not item:
                return None
            user, expires = item
            if expires <= now:
                del self._sessions[key]
                return None
            return user

    def destroy(self, token: str) -> None:
        if not token:
            return
        with self._lock:
            self._sessions.pop(self._session_key(token), None)

    @staticmethod
    def cookie_header(token: str, secure: bool = False) -> str:
        parts = [f'{SESSION_COOKIE}={token}', 'Path=/', 'HttpOnly', 'SameSite=Strict',
                 f'Max-Age={SESSION_TTL}']
        if secure:
            parts.append('Secure')
        return '; '.join(parts)

    @staticmethod
    def clear_cookie(secure: bool = False) -> str:
        parts = [f'{SESSION_COOKIE}=', 'Path=/', 'HttpOnly', 'SameSite=Strict', 'Max-Age=0']
        if secure:
            parts.append('Secure')
        return '; '.join(parts)


def main(argv=None) -> int:
    parser = argparse.ArgumentParser(prog='python -m rcpsp.auth', description='RCPSP Web 登录账号管理')
    sub = parser.add_subparsers(dest='command', required=True)
    setter = sub.add_parser('set-password', help='设置或重置登录账号密码')
    setter.add_argument('--user', default='admin', help='登录用户名（默认 admin）')
    setter.add_argument('--file', default=None, help='配置文件路径（默认 rcpsp/auth.local.json）')
    args = parser.parse_args(argv)

    if args.command != 'set-password':
        return 1
    username = input(f'用户名 [{args.user}]: ').strip() or args.user
    while True:
        password = getpass.getpass('密码（至少 10 位，建议 16 位以上随机串）: ')
        if len(password) < 10:
            print('密码太短，至少 10 个字符。')
            continue
        if password != getpass.getpass('再输入一次: '):
            print('两次输入不一致，请重来。')
            continue
        break
    target = save_settings(username, password, args.file)
    print(f'已写入 {target}（权限 600）。启动服务后使用该账号登录。')
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
