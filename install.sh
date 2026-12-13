#!/usr/bin/env bash
# RCPSP Web — Linux / macOS 依赖安装（等价于 Windows 的 windows/安装依赖.cmd）
# 用法：./install.sh      （没有执行权限时：bash install.sh）
set -euo pipefail

cd "$(dirname "$0")"

case "$(uname -s)" in
  MINGW*|MSYS*|CYGWIN*)
    echo "检测到 Windows 环境：请使用 windows/安装依赖.cmd 和 windows/启动Web.cmd。" >&2
    exit 1
    ;;
esac

pick_python() {
  for cand in python3 python; do
    if command -v "$cand" >/dev/null 2>&1; then
      printf '%s' "$cand"
      return 0
    fi
  done
  return 1
}

if ! PY="$(pick_python)"; then
  echo "未找到 Python。请先安装 Python 3.10 或更高版本："
  echo "  Ubuntu / Debian : sudo apt install python3 python3-venv"
  echo "  CentOS / RHEL   : sudo dnf install python3"
  exit 1
fi

if ! "$PY" -c 'import sys; sys.exit(0 if sys.version_info >= (3, 10) else 1)'; then
  echo "需要 Python 3.10+，当前是 $("$PY" -V 2>&1)"
  exit 1
fi

if [ ! -x .venv/bin/python ]; then
  echo "[1/3] 创建虚拟环境 .venv ..."
  if ! "$PY" -m venv .venv; then
    echo "标准 venv 创建失败（通常是缺 ensurepip），改用 --without-pip 后补 pip ..."
    rm -rf .venv
    if ! "$PY" -m venv --without-pip .venv; then
      echo "创建虚拟环境失败。Debian / Ubuntu 需要先安装 python3-venv（或对应版本的 python3.X-venv）。"
      exit 1
    fi
  fi
else
  echo "[1/3] 复用已有虚拟环境 .venv"
fi

VPY=.venv/bin/python

# 最小化系统常常没有 python3-venv：venv 能建出来但没有 pip，这里补齐
if ! "$VPY" -m pip --version >/dev/null 2>&1; then
  echo "[1/3] 虚拟环境缺少 pip，尝试 ensurepip ..."
  "$VPY" -m ensurepip --upgrade >/dev/null 2>&1 || true
fi
if ! "$VPY" -m pip --version >/dev/null 2>&1; then
  echo "[1/3] ensurepip 不可用，改用 get-pip.py 引导 pip ..."
  GETPIP="${TMPDIR:-/tmp}/rcpsp-get-pip.py"
  if command -v curl >/dev/null 2>&1; then
    curl -fsSL https://bootstrap.pypa.io/get-pip.py -o "$GETPIP"
  elif command -v wget >/dev/null 2>&1; then
    wget -qO "$GETPIP" https://bootstrap.pypa.io/get-pip.py
  else
    echo "需要 curl 或 wget 下载 get-pip.py；或安装 python3-venv 后删掉 .venv 重跑。" >&2
    exit 1
  fi
  "$VPY" "$GETPIP"
fi
if ! "$VPY" -m pip --version >/dev/null 2>&1; then
  echo "pip 仍然不可用。请安装 python3-venv / python3.X-venv，然后 rm -rf .venv && ./install.sh" >&2
  exit 1
fi

echo "[2/3] 升级 pip ..."
"$VPY" -m pip install --upgrade pip || echo "pip 升级失败，继续使用自带版本。"

echo "[3/3] 安装 requirements.txt ..."
if ! "$VPY" -m pip install -r requirements.txt; then
  echo
  echo "安装失败。可改用国内镜像重试："
  echo "  $VPY -m pip install -r requirements.txt -i https://pypi.tuna.tsinghua.edu.cn/simple"
  echo "或先设置 PIP_INDEX_URL 再重新运行 ./install.sh"
  exit 1
fi

echo
echo "完成。启动服务：./start.sh"
echo "首次启动前先设置登录密码："
echo "  $VPY -m rcpsp.auth set-password"
echo "可选：把 PSPLIB 数据集索引进库（先设置 RCPSP_PSPLIB 指向数据根目录）："
echo "  $VPY -m rcpsp.db.migrate"
