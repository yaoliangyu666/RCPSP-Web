#!/usr/bin/env bash
# RCPSP Web 服务器部署：systemd 常驻 + 可选 Caddy 自动 HTTPS
#
# 用法（root）：
#   sudo ./deploy/setup.sh                       # 只装 systemd，应用监听 127.0.0.1:8765
#   sudo ./deploy/setup.sh rcpsp.example.com     # 同时配置 Caddy，自动申请/续期 HTTPS 证书
#
# 日常只需要改 deploy/rcpsp.env，然后：
#   sudo ./deploy/setup.sh            # 重新生成并重启服务
set -euo pipefail

PROJECT_DIR=$(cd "$(dirname "$0")/.." && pwd)
DOMAIN="${1:-${DOMAIN:-}}"
SERVICE_NAME=rcpsp
SERVICE_FILE="/etc/systemd/system/${SERVICE_NAME}.service"
ENV_EXAMPLE="$PROJECT_DIR/deploy/rcpsp.env.example"
ENV_FILE="$PROJECT_DIR/deploy/rcpsp.env"
SERVICE_USER="${SERVICE_USER:-root}"

say() { printf '\n==> %s\n' "$*"; }
die() { printf '\n错误：%s\n' "$*" >&2; exit 1; }

if [ -n "$DOMAIN" ] && ! [[ "$DOMAIN" =~ ^[A-Za-z0-9.-]+$ ]]; then
  die '域名格式不正确：只填 rcpsp.example.com 这样的域名，不要带 https:// 或路径'
fi

[ "$(id -u)" -eq 0 ] || die '请用 root 运行：sudo ./deploy/setup.sh [域名]'
[ -x "$PROJECT_DIR/.venv/bin/python" ] || die "未找到 $PROJECT_DIR/.venv，请先运行 ./install.sh"

if [ ! -f "$ENV_FILE" ]; then
  say "创建 deploy/rcpsp.env（来自 rcpsp.env.example）"
  cp "$ENV_EXAMPLE" "$ENV_FILE"
  chmod 600 "$ENV_FILE"
fi

read_env() {
  # 只读取需要的键，避免把数据库密码里的 & ? # 当成 shell 语法执行
  local key=$1 fallback=$2 line value
  line=$(grep -E "^${key}=" "$ENV_FILE" 2>/dev/null | tail -n 1 || true)
  if [ -z "$line" ]; then
    printf '%s' "$fallback"
    return
  fi
  value=${line#*=}
  value=${value%$'\r'}
  case "$value" in
    \"*\") value=${value#\"}; value=${value%\"} ;;
    \'*\') value=${value#\'}; value=${value%\'} ;;
  esac
  printf '%s' "$value"
}

PORT=$(read_env RCPSP_PORT 8765)
HOST=$(read_env RCPSP_HOST 127.0.0.1)
if [ "$HOST" != "127.0.0.1" ]; then
  echo "注意：RCPSP_HOST=$HOST，应用会直接对网络开放。建议保持 127.0.0.1，由 Caddy 反向代理。"
fi
DISPLAY_HOST="$HOST"
[ "$HOST" = "0.0.0.0" ] && DISPLAY_HOST=127.0.0.1

LOG_FILE=$(read_env RCPSP_LOG_FILE "")
case "$LOG_FILE" in
  "") LOG_DIR="$PROJECT_DIR/logs" ;;
  /*) LOG_DIR=$(dirname "$LOG_FILE") ;;
  *) LOG_DIR="$PROJECT_DIR/$(dirname "$LOG_FILE")" ;;
esac
mkdir -p "$LOG_DIR"
if [ "$SERVICE_USER" != "root" ]; then
  chown -R "$SERVICE_USER" "$LOG_DIR" 2>/dev/null || true
fi

AUTH_FILE=$(read_env RCPSP_AUTH_FILE "$PROJECT_DIR/rcpsp/auth.local.json")
case "$AUTH_FILE" in
  /*) ;;
  *) AUTH_FILE="$PROJECT_DIR/$AUTH_FILE" ;;
esac
if [ ! -f "$AUTH_FILE" ]; then
  [ -t 0 ] || die "缺少登录配置 $AUTH_FILE。请先运行：.venv/bin/python -m rcpsp.auth set-password"
  say '还没有登录密码，现在设置（输入不会显示）'
  ( cd "$PROJECT_DIR" && .venv/bin/python -m rcpsp.auth set-password )
fi

if command -v ss >/dev/null 2>&1 && ss -lntp 2>/dev/null | grep -q ":${PORT} "; then
  if ! systemctl is-active --quiet "$SERVICE_NAME"; then
    die "端口 $PORT 已被占用。请先停止手动启动的服务：pkill -f 'rcpsp.server'"
  fi
fi

say "写入 systemd 服务 $SERVICE_FILE"
sed -e "s|__PROJECT_DIR__|$PROJECT_DIR|g" \
    -e "s|__ENV_FILE__|$ENV_FILE|g" \
    -e "s|__USER__|$SERVICE_USER|g" \
    "$PROJECT_DIR/deploy/rcpsp.service.in" > "$SERVICE_FILE"
chmod 644 "$SERVICE_FILE"

systemctl daemon-reload
systemctl enable "$SERVICE_NAME" >/dev/null 2>&1 || true
systemctl restart "$SERVICE_NAME"
sleep 1
if ! systemctl is-active --quiet "$SERVICE_NAME"; then
  systemctl --no-pager --lines=20 status "$SERVICE_NAME" || true
  die '服务没有正常启动，查看上面的日志'
fi
say "应用已启动：$HOST:$PORT"

if [ -n "$DOMAIN" ]; then
  if ! command -v caddy >/dev/null 2>&1; then
    cat <<'EOF'

应用已经以 systemd 启动，但还没有安装 Caddy，HTTPS 未配置。
先执行：
  apt update && apt install -y caddy
然后重跑：
  sudo ./deploy/setup.sh 你的域名
EOF
    exit 1
  fi

  say "配置 Caddy：$DOMAIN -> 127.0.0.1:$PORT"
  CADDYFILE=/etc/caddy/Caddyfile
  if [ -f "$CADDYFILE" ]; then
    BACKUP="$CADDYFILE.bak.$(date +%Y%m%d%H%M%S)"
    cp "$CADDYFILE" "$BACKUP"
    echo "已备份原 Caddyfile 到 $BACKUP"
  fi
  sed -e "s|__DOMAIN__|$DOMAIN|g" \
      -e "s|__UPSTREAM__|127.0.0.1:$PORT|g" \
      "$PROJECT_DIR/deploy/Caddyfile.in" > "$CADDYFILE"
  if ! caddy validate --config "$CADDYFILE" >/dev/null 2>&1; then
    if [ -n "${BACKUP:-}" ]; then
      cp "$BACKUP" "$CADDYFILE"
    else
      rm -f "$CADDYFILE"
    fi
    die 'Caddyfile 校验失败，已恢复原配置'
  fi

  # 反代后启用 Secure Cookie，并按真实客户端 IP 做登录限流
  for kv in RCPSP_COOKIE_SECURE=1 RCPSP_TRUST_PROXY=1; do
    key=${kv%%=*}
    if grep -q "^${key}=" "$ENV_FILE"; then
      sed -i "s|^${key}=.*|${kv}|" "$ENV_FILE"
    else
      echo "$kv" >> "$ENV_FILE"
    fi
  done
  systemctl restart "$SERVICE_NAME"
  sleep 1
  if ! systemctl is-active --quiet "$SERVICE_NAME"; then
    systemctl --no-pager --lines=20 status "$SERVICE_NAME" || true
    die '启用 HTTPS 配置后服务没有正常启动'
  fi
  systemctl enable caddy >/dev/null 2>&1 || true
  systemctl reload caddy 2>/dev/null || systemctl restart caddy
  say "HTTPS 已启用（首次访问由 Caddy 自动申请证书）"
fi

cat <<EOF

部署完成。

  配置文件：$ENV_FILE        # 改这里，然后重跑 sudo ./deploy/setup.sh
  服务管理：systemctl status|restart|stop $SERVICE_NAME
  日志：    journalctl -u $SERVICE_NAME -f

自检：
  ss -lntp | grep $PORT
  浏览器打开 $([ -n "$DOMAIN" ] && echo "https://$DOMAIN" || echo "http://$DISPLAY_HOST:$PORT")

如果要在公网用 HTTPS，请确认：
  1. 域名 A 记录已指向本机公网 IP
  2. 安全组/防火墙放行 80 和 443，8765 不要对公网开放
  3. 没有域名时跳过域名参数，用 SSH 隧道或 Cloudflare Tunnel 访问
EOF
