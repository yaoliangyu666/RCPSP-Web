"""Schema setup + one-shot imports.

用法：
    python -m rcpsp.db.migrate                  # 建表、导入 history.json、扫描 PSPLIB 实例入库
    python -m rcpsp.db.migrate --db-url mysql+pymysql://rcpsp:***@127.0.0.1:3308/rcpsp
    python -m rcpsp.db.migrate --copy-from archive/legacy-sqlite/rcpsp-sqlite-backup.db
    python -m rcpsp.db.migrate --no-history --no-instances
"""
from __future__ import annotations

import argparse
import json
import sys
import time
from datetime import datetime, timezone
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT))

from sqlalchemy import create_engine, select                       # noqa: E402
from sqlalchemy.orm import sessionmaker                           # noqa: E402

from rcpsp.db import repo                                               # noqa: E402
from rcpsp.db.models import Instance, Run, Schedule, Task               # noqa: E402


def _dt(value):
    return datetime.fromtimestamp(value, tz=timezone.utc) if value else None


def copy_from_sqlite(source, target_url=None) -> dict:
    """把旧 SQLite 库逐表复制到目标库；按主键去重，可重复执行。"""
    source = Path(source)
    if not source.is_file():
        raise SystemExit(f'源 SQLite 不存在：{source}')
    src = create_engine('sqlite:///' + source.resolve().as_posix(), future=True)
    Src = sessionmaker(bind=src, expire_on_commit=False, future=True)
    repo.init(target_url)
    with Src() as s:
        runs = []
        for run in s.scalars(select(Run)).all():
            runs.append((dict(id=run.id, kind=run.kind, name=run.name, dataset=run.dataset, text=run.text,
                              instance=run.instance, algorithms=run.algorithms, seeds=run.seeds,
                              parameters=run.parameters, timeout=run.timeout, workers=run.workers,
                              status=run.status, error=run.error, created_at=run.created_at,
                              started_at=run.started_at, finished_at=run.finished_at, owner=run.owner),
                         [(t.to_dict(), list(t.schedule.starts) if t.schedule else None)
                          for t in run.tasks]))
        instances = [dict(name=i.name, dataset=i.dataset, path=i.path, activities=i.activities,
                          resources=i.resources, known_best=i.known_best, lower_bound=i.lower_bound,
                          indexed_at=i.indexed_at) for i in s.scalars(select(Instance)).all()]
    counts = dict(runs=0, tasks=0, schedules=0, instances=0)
    with repo.session() as t:
        for row, task_rows in runs:
            if t.get(Run, row['id']):
                continue
            t.add(Run(**row))
            counts['runs'] += 1
            for data, starts in task_rows:
                task = Task(id=data['id'], run_id=row['id'], instance=data['instance'],
                            activities=data['activities'], resources=data['resources'],
                            known_best=data['known_best'], lower_bound=data['lower_bound'],
                            algorithm=data['algorithm'], algorithm_name=data['label'], seed=data['seed'],
                            parameters=data['parameters'], status=data['status'], makespan=data['makespan'],
                            solver_status=data['solver_status'], solver_bound=data['solver_bound'],
                            gap=data['gap'], elapsed=data['elapsed'], curve=data['curve'], error=data['error'],
                            created_at=_dt(data.get('created')), started_at=_dt(data.get('started')),
                            finished_at=_dt(data.get('finished')))
                t.add(task)
                counts['tasks'] += 1
                if starts is not None:
                    t.add(Schedule(task_id=task.id, starts=starts))
                    counts['schedules'] += 1
        for row in instances:
            if t.get(Instance, row['name']):
                continue
            t.add(Instance(**row))
            counts['instances'] += 1
        t.commit()
    return counts


def import_history(path: Path) -> tuple:
    """把旧的 history.json 迁进库；基准类记录只有汇总，跳过并报告。"""
    if not path.is_file():
        return 0, 0
    try:
        entries = json.loads(path.read_text(encoding='utf-8'))
    except (OSError, ValueError):
        return 0, 0
    imported = skipped = 0
    for entry in entries if isinstance(entries, list) else []:
        if entry.get('type') != 'solve' or not entry.get('result'):
            skipped += 1
            continue
        result = entry['result']
        run = repo.create_run(kind='solve', name=entry.get('algorithm', ''), dataset='',
                              text=entry.get('text') or '', instance=entry.get('instance') or '',
                              algorithms=[entry.get('algorithm_id') or entry.get('algorithm')],
                              seeds=[entry.get('seed') or 42], parameters=entry.get('parameters') or {},
                              timeout=120, workers=1)
        task_id = repo.add_tasks(run['id'], [dict(
            instance=entry.get('instance') or '', algorithm=entry.get('algorithm_id') or '',
            algorithm_name=entry.get('algorithm') or '', seed=entry.get('seed') or 42,
            parameters=entry.get('parameters') or {}, activities=len(result.get('starts') or []),
            known_best=None, lower_bound=result.get('lower_bound'))])[0]
        repo.finish_task(task_id, status='completed', starts=result.get('starts') or [],
                         makespan=result.get('makespan'), solver_status=result.get('status'),
                         solver_bound=result.get('solver_bound'), elapsed=entry.get('elapsed'))
        repo.refresh_run(run['id'])
        imported += 1
    return imported, skipped


def index_instances() -> dict:
    """扫描 PSPLIB 目录，把实例元数据写入登记表。"""
    from rcpsp import instances as dataset

    per_set = {}
    for set_id in dataset.SET_DIRS:
        rows = dataset.index(set_id)
        if not rows:
            continue
        repo.upsert_instances([dict(name=r['name'], set=set_id, activities=r['activities'],
                                    resources=r['resources'], known_best=r['known_best'],
                                    lower_bound=None) for r in rows])
        per_set[set_id] = len(rows)
    return per_set


def main(argv=None) -> int:
    parser = argparse.ArgumentParser(description='RCPSP Web 数据库初始化')
    parser.add_argument('--db', default=None, help='SQLite 文件路径（兼容旧用法）')
    parser.add_argument('--db-url', default=None, help='数据库连接串；默认读 RCPSP_DB_URL / db/config.local.json')
    parser.add_argument('--copy-from', default=None, help='把指定 SQLite 库整体复制到目标库')
    parser.add_argument('--no-copy', action='store_true', help='目标不是 SQLite 时不要自动迁移旧 SQLite 快照')
    parser.add_argument('--no-history', action='store_true', help='跳过 history.json 导入')
    parser.add_argument('--no-instances', action='store_true', help='跳过 PSPLIB 实例索引')
    args = parser.parse_args(argv)

    started = time.time()
    target = args.db_url or args.db
    repo.init(target)
    print(f'目标数据库: {repo.db_url()}')
    source = Path(args.copy_from) if args.copy_from else ROOT / 'db' / 'rcpsp.db'
    if not args.no_copy and not repo.db_url().startswith('sqlite') and source.is_file():
        counts = copy_from_sqlite(source, target)
        print(f'SQLite → 目标库迁移: {counts}')
    imported = skipped = 0
    if not args.no_history:
        imported, skipped = import_history(ROOT / 'history.json')
        print(f'history.json 导入: {imported} 条求解记录，跳过 {skipped} 条（基准汇总无逐实例明细）')
    if not args.no_instances:
        per_set = index_instances()
        print('实例索引: ' + (', '.join(f'{k} {v} 个' for k, v in per_set.items()) or '未找到数据集目录'))
    print(f'当前统计: {repo.counts()}  用时 {time.time() - started:.1f}s')
    return 0


if __name__ == '__main__':
    raise SystemExit(main())