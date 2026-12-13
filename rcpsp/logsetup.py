"""日志配置：文件轮转 + 可选 stderr（systemd 下自动进 journald）。

环境变量：
    RCPSP_LOG_LEVEL   DEBUG / INFO / WARNING / ERROR，默认 INFO
    RCPSP_LOG_FILE    日志文件路径，默认项目根目录 logs/rcpsp-web.log
    RCPSP_LOG_STDERR  设为 1 时同时输出到 stderr（systemd 下自动开启）
"""
from __future__ import annotations

import logging
import os
import sys
from logging.handlers import RotatingFileHandler
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LOG_DIR = ROOT / 'logs'
DEFAULT_LOG = LOG_DIR / 'rcpsp-web.log'
FORMAT = '%(asctime)s %(levelname)-7s [%(threadName)s] %(name)s %(message)s'


def log_level() -> int:
    name = (os.environ.get('RCPSP_LOG_LEVEL') or 'INFO').upper()
    return getattr(logging, name, logging.INFO)


def setup_logging() -> logging.Logger:
    """幂等：重复调用不会叠加 handler。"""
    logger = logging.getLogger('rcpsp')
    if logger.handlers:
        return logger

    level = log_level()
    logger.setLevel(level)
    formatter = logging.Formatter(FORMAT)

    path = Path(os.environ.get('RCPSP_LOG_FILE') or DEFAULT_LOG)
    used_file = True
    try:
        path.parent.mkdir(parents=True, exist_ok=True)
        handler: logging.Handler = RotatingFileHandler(
            path, maxBytes=5_000_000, backupCount=5, encoding='utf-8')
    except OSError:
        handler = logging.StreamHandler(sys.stderr)
        used_file = False
    handler.setFormatter(formatter)
    handler.setLevel(level)
    logger.addHandler(handler)

    # systemd 会设置 INVOCATION_ID，此时把日志同时写进 journald
    if used_file and (os.environ.get('RCPSP_LOG_STDERR') == '1' or os.environ.get('INVOCATION_ID')):
        console = logging.StreamHandler(sys.stderr)
        console.setFormatter(formatter)
        console.setLevel(level)
        logger.addHandler(console)

    logger.propagate = False
    return logger
