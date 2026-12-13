#!/usr/bin/env bash
# RCPSP Web — Linux / macOS 启动入口（等价于 Windows 的 windows/启动Web.cmd）
# 用法：
#   ./start.sh                      默认 http://127.0.0.1:8765
#   RCPSP_PORT=9000 ./start.sh      换端口
#   RCPSP_HOST=0.0.0.0 ./start.sh   允许局域网访问（注意防火墙）
#   RCPSP_DB=rcpsp/db/local.db      默认 SQLite 文件（也可用 RCPSP_DB_URL 指向 MySQL）
#   NO_OPEN=1 ./start.sh            无图形界面（SSH / 服务器）时不尝试开浏览器
# 其余参数原样传给服务，例如：./start.sh --port 9000
set -euo pipefail

cd "$(dirname "$0")"

case "$(uname -s)" in
  MINGW*|MSYS*|CYGWIN*)
    echo "检测到 Windows 环境：请使用 windows/启动Web.cmd。" >&2
    exit 1
    ;;
esac

if [ -x .venv/bin/python ]; then
  PY=.venv/bin/python
elif command -v python3 >/dev/null 2>&1; then
  PY=python3
elif command -v python >/dev/null 2>&1; then
  PY=python
else
  echo "未找到 Python，请先运行 ./install.sh" >&2
  exit 1
fi

ARGS=()

if [ -n "${RCPSP_PORT:-}" ]; then
  ARGS+=(--port "$RCPSP_PORT")
fi
if [ -n "${RCPSP_HOST:-}" ]; then
  ARGS+=(--host "$RCPSP_HOST")
fi
# 没有显式设置 MySQL 连接串时，允许用 RCPSP_DB 指定 SQLite 文件
if [ -z "${RCPSP_DB_URL:-}" ] && [ -n "${RCPSP_DB:-}" ]; then
  ARGS+=(--db "$RCPSP_DB")
fi

# 只有本地桌面环境才自动打开浏览器；SSH / 纯命令行下静默跳过
if [ "${NO_OPEN:-0}" != "1" ] && [ -z "${SSH_CONNECTION:-}" ] && [ -z "${SSH_CLIENT:-}" ]; then
  if [ "$(uname -s)" = "Darwin" ] || [ -n "${DISPLAY:-}${WAYLAND_DISPLAY:-}" ]; then
    ARGS+=(--open)
  fi
fi

exec "$PY" -m rcpsp.server ${ARGS[@]+"${ARGS[@]}"} "$@"
