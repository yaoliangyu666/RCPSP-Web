"""Local web server. Python 3.10+, standard library only (SQLAlchemy lives in the db layer).

路由分三类：工作台求解（/api/jobs*，兼容旧契约）、测试中心实验（/api/runs*、/api/benchmarks*）、
数据与实例（/api/validate、/api/check、/api/generate、/api/instances*）。所有任务状态都落在
MySQL（rcpsp 库）或指定的 SQLite 文件，服务重启后实验记录仍在。
"""
import argparse
import html
import json
import logging
import os
import secrets
import sys
import threading
import time
import webbrowser
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from urllib.parse import parse_qs, quote, urlsplit

from rcpsp import auth
from rcpsp.catalog import catalog, validate_request
from rcpsp.logsetup import setup_logging
try:
    from rcpsp.db import repo
except ImportError:      # 没装 SQLAlchemy 时给出可执行的修复指引，而不是抛栈
    sys.stderr.write('缺少依赖 SQLAlchemy。请先运行安装脚本（Windows: windows/安装依赖.cmd，Linux/macOS: ./install.sh），或：\n'
                     f'  {sys.executable} -m pip install -r requirements.txt\n')
    raise SystemExit(1)
from rcpsp.domain import generate, integer, parse_any, validate_result
from rcpsp import instances as dataset
from rcpsp.runner import Runner, create_batch_run, create_solve_run, project_for

TERMINAL = ('completed', 'failed', 'cancelled')
RUNNER: Runner | None = None
AUTH: auth.AuthManager | None = None
LOCK = threading.RLock()
STATUS_TEXT = {'optimal': '已证明最优', 'feasible': '可行解', 'heuristic': '启发式'}
LOG = logging.getLogger('rcpsp')
REQLOG = logging.getLogger('rcpsp.request')


def qint(query, key, default, low, high):
    """URL 查询参数一律是字符串，先转 int 再夹到合法区间。"""
    try:
        value = int((query.get(key) or [default])[0])
    except (TypeError, ValueError):
        value = default
    return min(max(value, low), high)


def job_view(task_id: str):
    """Rebuild the legacy job payload (with a freshly re-validated schedule) from the database."""
    task = repo.get_task(task_id)
    if not task:
        return None
    run = repo.get_run(task['run_id'], with_tasks=False)
    elapsed = task['elapsed']
    if task['status'] == 'running' and task['started']:
        elapsed = round(time.time() - task['started'], 2)
    job = dict(id=task['id'], status=task['status'], algorithm=task['label'], engine='python',
               elapsed=elapsed or 0, error=task['error'], created=task['created'],
               started=task['started'], finished=task['finished'], text=task['text'] or '',
               result=None, project=None)
    if task['status'] == 'running' and RUNNER:
        live = RUNNER.progress_for(task['id'])
        if live:
            job['progress'] = live
    if task['status'] == 'completed' and run:
        try:
            project = project_for(run, task)
            result = validate_result(project, dict(starts=task['starts'], makespan=task['makespan']))
            result.update(algorithm=task['label'], engine='python', parameters=task['parameters'],
                          seed=task['seed'], status=task['solver_status'])
            if task['solver_bound']:
                result['solver_bound'] = task['solver_bound']
            job['result'], job['project'] = result, project
        except Exception as exc:
            job['status'] = 'failed'
            job['error'] = f'历史结果复核失败：{exc}'
    return job


def attach_progress(run: dict):
    """Merge live per-task progress from the worker into a run payload."""
    if not run or RUNNER is None:
        return run
    for task in run.get('tasks') or []:
        if task.get('status') == 'running':
            live = RUNNER.progress_for(task['id'])
            if live:
                task['progress'] = live
    return run


def attach_run_progress(runs: list):
    """Add a `live` summary (fractional progress of running tasks) to run list rows."""
    if not runs or RUNNER is None:
        return runs
    active = repo.running_tasks_by_run([run['id'] for run in runs])
    for run in runs:
        task_ids = active.get(run['id'])
        if not task_ids:
            continue
        partial = 0.0
        for task_id in task_ids:
            live = RUNNER.progress_for(task_id)
            if live and live.get('total'):
                partial += min(1.0, max(0.0, (live.get('current') or 0) / live['total']))
        run['live'] = {'running': len(task_ids), 'partial': round(partial, 4)}
    return runs


def bench_view(run_id: str):
    run = repo.get_run(run_id)
    if not run:
        return None
    rows = []
    for t in run['tasks']:
        row = dict(instance=t['instance'], algorithm=t['algorithm'], label=t['label'], seed=t['seed'],
                   activities=t['activities'], resources=t['resources'], known_best=t['known_best'],
                   lower_bound=t['lower_bound'], makespan=t['makespan'], status=t['solver_status'],
                   gap=t['gap'], elapsed=t['elapsed'], error=t['error'])
        if t['status'] == 'running' and RUNNER:
            live = RUNNER.progress_for(t['id'])
            if live:
                row['progress'] = live
        rows.append(row)
    return dict(id=run['id'], set=run['dataset'], name=run['name'], algorithms=run['algorithms'],
                seeds=run['seeds'], names=sorted({r['instance'] for r in rows}), status=run['status'],
                done=run['done'], total=run['total'], created=run['created'], error=run['error'],
                rows=rows, summary=repo.run_summary(run['id']))


def runs_csv(run_id: str) -> str:
    view = bench_view(run_id)
    header = ['实例', '算法', '种子', '活动数', '资源数', '已知最优', '下界', '本次工期', '差距%', '求解状态', '耗时(秒)', '错误']
    rows = [header]
    for row in view['rows']:
        rows.append([row['instance'], row['label'], row['seed'], row['activities'], row['resources'],
                     row['known_best'], row['lower_bound'], row['makespan'], row['gap'],
                     STATUS_TEXT.get(row['status'], row['status'] or ''), row['elapsed'], row['error']])
    return '\ufeff' + '\r\n'.join(','.join('"' + str(c).replace('"', '""') + '"' for c in r) for r in rows) + '\r\n'


def history_entry(run: dict, task: dict | None = None):
    if run['kind'] == 'solve' and task:
        return dict(type='solve', id=task['id'], run_id=run['id'], created=run['created'],
                    algorithm=task['label'], instance=task['instance'], name='', makespan=task['makespan'],
                    status=task['solver_status'], task_status=task['status'], elapsed=task['elapsed'])
    return dict(type='benchmark', id=run['id'], run_id=run['id'], created=run['created'], set=run['dataset'],
                name=run['name'], algorithms=run['algorithms'], count=run['total'],
                done=run['done'], status=run['status'])


class Handler(BaseHTTPRequestHandler):
    def log_message(self, fmt, *args):
        pass

    # ── 请求日志：每个响应带 X-Request-ID，日志里用 req=... 对应 ──
    def send_response(self, code, message=None):
        self._status = code
        super().send_response(code, message)
        self.send_header('X-Request-ID', getattr(self, 'request_id', ''))

    def handle_one_request(self):
        self.request_id = secrets.token_hex(4)
        self._status = 0
        started = time.perf_counter()
        try:
            super().handle_one_request()
        finally:
            try:
                if getattr(self, 'command', '') and getattr(self, 'path', ''):
                    elapsed = (time.perf_counter() - started) * 1000
                    status = getattr(self, '_status', 0) or 500
                    line = (f'{self.command} {self.path[:300]} {status} {elapsed:.0f}ms '
                            f'ip={self.client_ip()} user={self.current_user() or "-"} req={self.request_id}')
                    if status >= 400 or elapsed >= 2000:
                        REQLOG.warning(line)
                    else:
                        REQLOG.debug(line)
            except Exception:
                pass

    # ── 登录 / 会话 ────────────────────────────────────────────────
    def cookie_token(self) -> str:
        for part in self.headers.get('Cookie', '').split(';'):
            name, _, value = part.strip().partition('=')
            if name == auth.SESSION_COOKIE:
                return value
        return ''

    def current_user(self) -> str | None:
        return AUTH.session_user(self.cookie_token()) if AUTH else None

    def client_ip(self) -> str:
        if os.environ.get('RCPSP_TRUST_PROXY') == '1':
            forwarded = self.headers.get('X-Forwarded-For', '')
            if forwarded:
                return forwarded.split(',')[0].strip()
        return self.client_address[0]

    def cookie_secure(self) -> bool:
        return (os.environ.get('RCPSP_COOKIE_SECURE') == '1'
                or self.headers.get('X-Forwarded-Proto', '').lower() == 'https')

    def same_origin(self) -> bool:
        """有 Origin 头时必须与当前 Host 同源（兼容 http / https 反代）。"""
        origin = self.headers.get('Origin')
        if not origin:
            return True
        host = urlsplit(origin).netloc
        ok = bool(host) and host == self.headers.get('Host', '')
        if not ok:
            LOG.warning('origin mismatch origin=%r host=%r', origin, self.headers.get('Host'))
        return ok

    @staticmethod
    def next_target(raw: str) -> str:
        """登录后跳转目标：只允许本站绝对路径，防开放重定向。"""
        if not raw or not raw.startswith('/') or raw.startswith('//') or '\\' in raw:
            return '/'
        if any(ord(ch) < 32 for ch in raw):
            return '/'
        parts = urlsplit(raw)
        return raw if not parts.scheme and not parts.netloc else '/'

    def redirect(self, location: str, status: int = 303, headers=None):
        self.send_response(status)
        self.send_header('Location', location)
        self.send_header('Content-Length', '0')
        self.send_header('Cache-Control', 'no-store')
        self.send_header('X-Frame-Options', 'DENY')
        self.send_header('Referrer-Policy', 'no-referrer')
        for name, value in headers or []:
            self.send_header(name, value)
        self.end_headers()

    def login_page(self, error: str = '', status: int = 200, next_path: str = '/', retry_after: int = 0):
        try:
            template = (Path(__file__).resolve().parents[1] / 'static' / 'login.html').read_text(encoding='utf-8')
        except OSError:
            return self.send(dict(error='登录页缺失，请检查 static/login.html'), 500)
        block = f'<p class="error" role="alert">{html.escape(error)}</p>' if error else ''
        raw = template.replace('{{ERROR}}', block).replace('{{NEXT}}', html.escape(next_path)).encode('utf-8')
        self.send_response(status)
        self.send_header('Content-Type', 'text/html; charset=utf-8')
        self.send_header('Content-Length', str(len(raw)))
        self.send_header('Cache-Control', 'no-store')
        self.send_header('X-Frame-Options', 'DENY')
        self.send_header('Referrer-Policy', 'same-origin')
        self.send_header('X-Content-Type-Options', 'nosniff')
        self.send_header('Content-Security-Policy',
                         "default-src 'none'; style-src 'unsafe-inline'; img-src data:; "
                         "form-action 'self'; base-uri 'none'; frame-ancestors 'none'")
        if retry_after:
            self.send_header('Retry-After', str(retry_after))
        self.end_headers()
        self.wfile.write(raw)

    def require_auth(self, route: str) -> bool:
        if self.current_user():
            return True
        if route.startswith('/api/') or 'application/json' in self.headers.get('Accept', ''):
            self.send(dict(error='请先登录'), 401)
        else:
            self.redirect('/login?next=' + quote(self.path or '/', safe='/'))
        return False

    def handle_login(self):
        if AUTH is None:
            return self.login_page('服务未配置登录账号', 500)
        if not self.same_origin():
            return self.login_page('不接受跨站登录请求', 403)
        if 'application/x-www-form-urlencoded' not in self.headers.get('Content-Type', ''):
            return self.login_page('登录表单格式不正确', 400)
        try:
            length = int(self.headers.get('Content-Length', '0') or 0)
        except ValueError:
            length = 0
        if not 0 < length <= 4096:
            return self.login_page('登录请求为空或过大', 400)
        form = parse_qs(self.rfile.read(length).decode('utf-8'), keep_blank_values=True)
        username = (form.get('username') or [''])[0].strip()
        password = (form.get('password') or [''])[0]
        next_path = self.next_target((form.get('next') or [''])[0])
        ip = self.client_ip()
        try:
            ok = AUTH.authenticate(username, password, ip)
        except auth.RateLimited as exc:
            LOG.warning('login rate-limited ip=%s', ip)
            return self.login_page(f'尝试次数过多，请 {exc.retry_after} 秒后再试',
                                   429, next_path, exc.retry_after)
        if not ok:
            time.sleep(auth.FAIL_DELAY)
            LOG.warning('login failed ip=%s', ip)
            return self.login_page('账号或密码不正确', 401, next_path)
        token = AUTH.create_session()
        LOG.info('login ok ip=%s', ip)
        self.redirect(next_path, headers=[('Set-Cookie', AUTH.cookie_header(token, self.cookie_secure()))])

    def handle_logout(self):
        if not self.same_origin():
            return self.send(dict(error='不接受跨站请求'), 403)
        token = self.cookie_token()
        if AUTH:
            AUTH.destroy(token)
        cookie = AUTH.clear_cookie(self.cookie_secure()) if AUTH else ''
        self.redirect('/login', headers=[('Set-Cookie', cookie)] if cookie else [])

    def send(self, value, status=200):
        raw = json.dumps(value, ensure_ascii=False, allow_nan=False, default=str).encode('utf-8')
        self.send_response(status)
        self.send_header('Content-Type', 'application/json; charset=utf-8')
        self.send_header('Content-Length', str(len(raw)))
        self.send_header('Cache-Control', 'no-store')
        self.send_header('X-Content-Type-Options', 'nosniff')
        self.send_header('X-Frame-Options', 'DENY')
        self.send_header('Referrer-Policy', 'no-referrer')
        self.end_headers()
        self.wfile.write(raw)

    def send_csv(self, text, filename):
        raw = text.encode('utf-8')
        self.send_response(200)
        self.send_header('Content-Type', 'text/csv; charset=utf-8')
        self.send_header('Content-Disposition', f'attachment; filename="{filename}"')
        self.send_header('Content-Length', str(len(raw)))
        self.send_header('Cache-Control', 'no-store')
        self.send_header('X-Content-Type-Options', 'nosniff')
        self.send_header('X-Frame-Options', 'DENY')
        self.send_header('Referrer-Policy', 'no-referrer')
        self.end_headers()
        self.wfile.write(raw)

    def read_body(self):
        if not self.same_origin():
            raise ValueError('不接受跨站请求')
        if 'application/json' not in self.headers.get('Content-Type', ''):
            raise ValueError('请使用 application/json 请求')
        length = int(self.headers.get('Content-Length', '0'))
        if not 0 < length <= 250_000:
            raise ValueError('请求为空或超过 250 KB')
        value = json.loads(self.rfile.read(length).decode('utf-8'))
        if not isinstance(value, dict):
            raise ValueError('请求必须是 JSON 对象')
        return value

    def do_GET(self):
        try:
            route = urlsplit(self.path).path
            if route == '/login':
                if self.current_user():
                    return self.redirect('/')
                query = parse_qs(urlsplit(self.path).query)
                return self.login_page(next_path=self.next_target((query.get('next') or [''])[0]))
            if route == '/api/health':
                if not self.current_user():
                    return self.send(dict(ok=True))
                return self.send(dict(ok=True, engine='python', workers=RUNNER.workers if RUNNER else 0,
                                      db=repo.counts()))
            if not self.require_auth(route):
                return
            self.route_get()
        except (ValueError, TypeError, KeyError, UnicodeError) as exc:
            self.send(dict(error=str(exc)), 400)
        except (BrokenPipeError, ConnectionResetError):
            pass
        except Exception as exc:
            LOG.exception('%s %s failed', self.command, self.path)
            self.send(dict(error=f'服务内部错误：{type(exc).__name__}: {exc}'), 500)

    def route_get(self):
        route = urlsplit(self.path).path
        query = parse_qs(urlsplit(self.path).query)
        if route == '/api/algorithms':
            return self.send(dict(algorithms=catalog(), engine='python'))
        if route == '/api/example':
            return self.send(dict(text=(dataset.ROOT / 'examples' / 'original.txt').read_text(encoding='utf-8-sig')))
        if route == '/api/psplib-example':
            return self.send(dict(text=(dataset.ROOT / 'examples' / 'psplib' / 'j301_1.sm').read_text(encoding='utf-8'),
                                  name='j301_1.sm'))
        if route == '/api/instances':
            set_id = (query.get('set') or [''])[0]
            if set_id:
                stored = dataset.db_list(set_id, (query.get('q') or [''])[0])
                if stored:
                    return self.send(dict(set=set_id, items=stored, source='db'))
                return self.send(dict(set=set_id, items=dataset.index(set_id), source='disk'))
            return self.send(dict(sets=dataset.sets(), roots=[str(p) for p in dataset.candidate_roots()],
                                  stats=repo.instance_stats()))
        if route == '/api/instance':
            try:
                set_id, name = (query.get('set') or [''])[0], (query.get('name') or [''])[0]
                return self.send(dict(set=set_id, name=name, text=dataset.read(set_id, name)))
            except ValueError as exc:
                return self.send(dict(error=str(exc)), 400)
        if route == '/api/runs':
            kind = (query.get('kind') or [''])[0] or None
            return self.send(dict(runs=attach_run_progress(repo.list_runs(qint(query, 'limit', 50, 1, 200), kind))))
        if route.startswith('/api/runs/'):
            parts = route.split('/')
            run_id = parts[3]
            run = repo.get_run(run_id)
            if not run:
                return self.send(dict(error='实验不存在'), 404)
            if len(parts) > 4 and parts[4] == 'csv':
                label = run['dataset'] or run['name'] or run_id[:8]
                return self.send_csv(runs_csv(run_id), f'rcpsp-run-{label}.csv')
            if (query.get('curves') or ['1'])[0] == '0':
                for task in run.get('tasks') or []:
                    task['curve'] = []
            run['summary'] = repo.run_summary(run_id)
            return self.send(attach_progress(run))
        if route == '/api/benchmarks':
            return self.send(dict(benchmarks=[bench_view(r['id']) for r in repo.list_runs(20, 'benchmark')]))
        if route.startswith('/api/benchmarks/'):
            parts = route.split('/')
            if len(parts) > 4 and parts[4] == 'csv':
                if not repo.get_run(parts[3]):
                    return self.send(dict(error='基准任务不存在'), 404)
                return self.send_csv(runs_csv(parts[3]), f'rcpsp-benchmark-{parts[3][:8]}.csv')
            view = bench_view(parts[3])
            return self.send(view) if view else self.send(dict(error='基准任务不存在'), 404)
        if route == '/api/history':
            runs = repo.list_runs(qint(query, 'limit', 60, 1, 200))
            firsts = repo.solve_tasks([run['id'] for run in runs if run['kind'] == 'solve'])
            items = [history_entry(run, firsts.get(run['id'])) if run['kind'] == 'solve' else history_entry(run)
                     for run in runs]
            return self.send(dict(history=items))
        if route.startswith('/api/history/'):
            ident = route.rsplit('/', 1)[-1]
            task = repo.get_task(ident)
            if task:
                view = job_view(ident)
                return self.send(dict(view, text=view['text'], result=view['result'])) if view else self.send(dict(error='历史记录不存在'), 404)
            run = repo.get_run(ident)
            return self.send(run) if run else self.send(dict(error='历史记录不存在'), 404)
        if route == '/api/jobs':
            jobs = [dict(id=task['id'], status=task['status'], algorithm=task['label'],
                         elapsed=task['elapsed'], error=task['error'], makespan=task['makespan'])
                    for task in repo.recent_solve_tasks(40)]
            return self.send(dict(jobs=jobs))
        if route.startswith('/api/jobs/'):
            job = job_view(route.rsplit('/', 1)[-1])
            if not job:
                return self.send(dict(error='任务不存在'), 404)
            return self.send(job)
        files = {'/': ('index.html', 'text/html'), '/app.js': ('app.js', 'text/javascript'),
                 '/testcenter.js': ('testcenter.js', 'text/javascript'), '/style.css': ('style.css', 'text/css')}
        if route not in files:
            return self.send(dict(error='页面不存在'), 404)
        name, content_type = files[route]
        path = dataset.ROOT / 'static' / name
        raw = path.read_bytes()
        stat = path.stat()
        etag = f'W/"{int(stat.st_mtime)}-{len(raw)}"'
        if self.headers.get('If-None-Match') == etag:
            self.send_response(304)
            self.send_header('ETag', etag)
            self.end_headers()
            return
        self.send_response(200)
        self.send_header('Content-Type', content_type + '; charset=utf-8')
        self.send_header('Content-Length', str(len(raw)))
        self.send_header('Cache-Control', 'no-cache')
        self.send_header('ETag', etag)
        self.send_header('X-Content-Type-Options', 'nosniff')
        self.send_header('X-Frame-Options', 'DENY')
        self.send_header('Referrer-Policy', 'same-origin')
        self.send_header('Content-Security-Policy', "default-src 'self'; script-src 'self'; style-src 'self' 'unsafe-inline'; img-src 'self' data:; object-src 'none'; frame-ancestors 'none'")
        self.end_headers()
        self.wfile.write(raw)

    def do_POST(self):
        route = urlsplit(self.path).path
        if route == '/login':
            try:
                return self.handle_login()
            except (ValueError, UnicodeError) as exc:
                return self.login_page(str(exc), 400)
            except (BrokenPipeError, ConnectionResetError):
                return
            except Exception:
                LOG.exception('login failed')
                return self.login_page('登录失败，请稍后重试', 500)
        if route == '/logout':
            return self.handle_logout()
        if not self.require_auth(route):
            return
        try:
            body = self.read_body()
            if route == '/api/validate':
                return self.send(dict(project=dataset.annotate(parse_any(body.get('text')), body.get('name'))))
            if route == '/api/check':
                project = dataset.annotate(parse_any(body.get('text')), body.get('name'))
                starts = body.get('starts')
                if not isinstance(starts, list) or len(starts) != project['n']:
                    raise ValueError('开始时间列表长度与活动数不符')
                ends = [s + d for s, d in zip(starts, project['durations'])]
                try:
                    result = validate_result(project, dict(starts=starts, makespan=max(ends)))
                except ValueError as exc:
                    return self.send(dict(ok=False, error=str(exc)))
                return self.send(dict(ok=True, makespan=result['makespan']))
            if route == '/api/generate':
                text = generate(body.get('activities', 20), body.get('resources', 3), body.get('seed', 42))
                return self.send(dict(text=text, project=parse_any(text)))
            if route == '/api/jobs':
                spec, params, seed = validate_request(body)
                with LOCK:
                    if dataset.pending() > 300:
                        return self.send(dict(error='任务队列过长，请等待运行结束'), 429)
                    run_id, task_id = create_solve_run(body.get('text'), body.get('name', ''), spec['id'],
                                                       params, seed)
                return self.send(dict(id=task_id, run_id=run_id), 202)
            if route.startswith('/api/jobs/') and route.endswith('/cancel'):
                task_id = route.split('/')[-2]
                task = repo.get_task(task_id)
                if not task:
                    return self.send(dict(error='任务不存在'), 404)
                if RUNNER and task['status'] == 'running':
                    RUNNER.kill(task_id)
                repo.cancel_task(task_id)
                fresh = repo.get_task(task_id)
                return self.send(dict(status=fresh['status']))
            if route == '/api/runs':
                run_id = create_batch_run(str(body.get('name') or '')[:120], body.get('set'),
                                          body.get('names') or [], body.get('algorithms') or [],
                                          body.get('parameters') or {}, body.get('seeds') or [42],
                                          integer(body.get('timeout', 30), '单例超时', 1, 300),
                                          integer(body.get('workers', 4), '并发数', 1, 16),
                                          dataset.MAX_CELLS)
                return self.send(dict(id=run_id), 202)
            if route == '/api/benchmarks':
                run_id = create_batch_run(str(body.get('name') or '')[:120], body.get('set'),
                                          body.get('names') or [], body.get('algorithms') or ['ortools'],
                                          body.get('parameters') or {}, [body.get('seed', 42)],
                                          integer(body.get('timeout', 30), '单例超时', 1, 300),
                                          RUNNER.workers if RUNNER else 4, dataset.MAX_CELLS)
                return self.send(dict(id=run_id), 202)
            if route.startswith('/api/runs/') or route.startswith('/api/benchmarks/'):
                run_id = route.split('/')[3]
                if route.endswith('/cancel'):
                    active = repo.running_task_ids(run_id)
                    if repo.cancel_run(run_id) is None:
                        return self.send(dict(error='实验不存在'), 404)
                    killed = 0
                    if RUNNER:
                        for task_id in active:
                            RUNNER.kill(task_id)
                            killed += 1
                    return self.send(dict(status='cancelled', killed=killed))
                if route.endswith('/delete') or route.endswith('/remove'):
                    return self.send(dict(deleted=repo.delete_run(run_id)))
                return self.send(dict(error='接口不存在'), 404)
            if route == '/api/instances/rescan':
                from rcpsp.db.migrate import index_instances
                return self.send(dict(indexed=index_instances(), stats=repo.instance_stats()))
            return self.send(dict(error='接口不存在'), 404)
        except (ValueError, TypeError, KeyError, UnicodeError) as exc:
            return self.send(dict(error=str(exc)), 400)
        except (BrokenPipeError, ConnectionResetError):
            pass
        except Exception as exc:
            LOG.exception('%s %s failed', self.command, self.path)
            return self.send(dict(error=f'服务内部错误：{type(exc).__name__}: {exc}'), 500)


def main():
    global RUNNER, AUTH
    parser = argparse.ArgumentParser()
    parser.add_argument('--port', type=int, default=8765)
    parser.add_argument('--host', default='127.0.0.1',
                        help='监听地址（默认仅本机；0.0.0.0 可供局域网访问）')
    parser.add_argument('--open', action='store_true')
    parser.add_argument('--workers', type=int, default=4, help='同时求解的任务数')
    parser.add_argument('--db', default=None, help='SQLite 文件路径（可选）')
    parser.add_argument('--db-url', default=None,
                        help='数据库连接串，例如 mysql+pymysql://用户:密码@127.0.0.1:3306/rcpsp')
    args = parser.parse_args()
    setup_logging()
    try:
        settings = auth.load_settings()
    except auth.AuthConfigError as exc:
        print(f'登录配置错误：{exc}', file=sys.stderr)
        raise SystemExit(1)
    if settings is None:
        print('未设置登录密码，服务不会启动。请先执行：', file=sys.stderr)
        print('  .venv/bin/python -m rcpsp.auth set-password', file=sys.stderr)
        print('  （Windows: .venv\\Scripts\\python.exe -m rcpsp.auth set-password）', file=sys.stderr)
        raise SystemExit(1)
    AUTH = auth.AuthManager(settings)
    try:
        repo.init(args.db_url or args.db)
    except Exception as exc:
        LOG.exception('database init failed')
        print(f'数据库连接失败：{exc}', file=sys.stderr)
        print('请检查 rcpsp/db/config.local.json（可从 config.example.json 复制并填写），'
              '或改用环境变量 RCPSP_DB_URL / 启动参数 --db-url。'
              '也可以先用 SQLite 启动：python -m rcpsp.server --db rcpsp/db/local.db', file=sys.stderr)
        raise SystemExit(1)
    repo.reset_orphans()
    RUNNER = Runner(args.workers)
    RUNNER.start()
    server = ThreadingHTTPServer((args.host, args.port), Handler)
    display = '127.0.0.1' if args.host in ('0.0.0.0', '::') else args.host
    url = f'http://{display}:{args.port}'
    LOG.info('start host=%s port=%s workers=%s db=%s', args.host, args.port, args.workers, repo.db_url())
    print(f'RCPSP Web: {url}', flush=True)
    print(f'Engine: pure Python · workers={args.workers} · db={repo.db_url()}', flush=True)
    print('Login: 单用户登录已启用', flush=True)
    if args.open:
        webbrowser.open(url)
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass
    finally:
        LOG.info('server stopped')
        RUNNER.shutdown()
        server.server_close()


if __name__ == '__main__':
    main()
