"""PSPLIB dataset discovery: list standard benchmark instances without touching the disk twice.

The full sets (j30/j60/j90/j120, 2044 .sm files) live outside the project on this machine;
the project only ships a couple of samples plus the published-best tables. This module
locates whichever roots exist, indexes them lazily in memory, and safely reads one file.
"""
import os
import re
from pathlib import Path

from rcpsp.domain import psplib_known_best

ROOT = Path(__file__).resolve().parents[1]
# 每个数据集根目录下按 <size>task 存放实例；examples/psplib 只放了少量样例。
SET_DIRS = {'j30': '30task', 'j60': '60task', 'j90': '90task', 'j120': '120task'}
MAX_CELLS = 600
SAFE_NAME = re.compile(r'^[A-Za-z0-9_\-]{1,60}\.sm$')
_HEAD_N = re.compile(r'jobs \(incl\. supersource/sink\s*\)\s*:\s*(\d+)')
_HEAD_R = re.compile(r'-\s*renewable\s*:\s*(\d+)')
_ORDER = re.compile(r'^j(30|60|90|120)(\d{1,2})_(\d{1,2})\.sm$')


def candidate_roots():
    """Dataset roots to scan, most authoritative first (env RCPSP_PSPLIB wins)."""
    raw = [os.environ.get('RCPSP_PSPLIB', ''), r'F:\六月雨\rcpsp', str(ROOT / 'examples' / 'psplib')]
    return [Path(p) for p in raw if p and Path(p).is_dir()]


def _sort_key(name):
    m = _ORDER.match(name)
    return (int(m.group(2)), int(m.group(3))) if m else (999, 999)


def _scan(directory):
    items = []
    for path in sorted(directory.glob('*.sm'), key=lambda p: _sort_key(p.name)):
        try:
            head = path.read_text(encoding='utf-8', errors='replace')[:2000]
        except OSError:
            continue
        m, r = _HEAD_N.search(head), _HEAD_R.search(head)
        if not m or not r:
            continue
        items.append(dict(name=path.name, activities=int(m.group(1)), resources=int(r.group(1)),
                          known_best=psplib_known_best(path.name)))
    return items


_INDEX = {}


def index(set_id):
    """Instances of one set, cached per process."""
    if set_id not in _INDEX:
        found = []
        for root in candidate_roots():
            directory = root / SET_DIRS.get(set_id, '') if set_id in SET_DIRS else root
            if directory.is_dir():
                found = _scan(directory)
                if found:
                    break
        _INDEX[set_id] = found
    return _INDEX[set_id]


def sets():
    out = []
    for set_id in SET_DIRS:
        items = index(set_id)
        if items:
            out.append(dict(id=set_id, count=len(items),
                            known_best=sum(1 for i in items if i['known_best'])))
    return out


def annotate(project, name):
    """Attach PSPLIB metadata (instance id + published best makespan) when applicable."""
    if project.get('format') == 'psplib':
        project['instance'] = str(name or '')[:120]
        project['known_best'] = psplib_known_best(project['instance'])
    return project


def db_list(set_id=None, q=''):
    """实例登记表（测试中心用）。库里没有记录时返回空列表，调用方回退到磁盘扫描。"""
    try:
        from rcpsp.db import repo
        return repo.list_instances(set_id, q)
    except Exception:
        return []


def pending():
    """仍在排队/运行的任务数，用于队列上限判断。"""
    try:
        from rcpsp.db import repo
        return repo.pending()
    except Exception:
        return 0


def read(set_id, name):
    """Return the raw .sm text for one instance, or None when it is not available."""
    if set_id not in SET_DIRS or not SAFE_NAME.match(name or ''):
        raise ValueError('实例名称不合法')
    for root in candidate_roots():
        directory = root / SET_DIRS[set_id]
        path = directory / name
        if path.is_file() and path.resolve().is_relative_to(directory.resolve()):
            return path.read_text(encoding='utf-8', errors='replace')
    raise ValueError(f'未找到实例 {set_id}/{name}')
