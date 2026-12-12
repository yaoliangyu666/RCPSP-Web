"""Database access layer: engine lifecycle, schema creation and run/task operations.

默认后端是 MySQL：连接信息读 `db/config.local.json`（可从 `config.example.json` 复制），
也可以用环境变量 `RCPSP_DB_URL` 或 `RCPSP_CONFIG` 指定；代码里不内置任何地址或密码。
传入 SQLite 文件路径或 `sqlite:///...` 时同样可用。所有跨线程访问都开独立 Session。
"""
from __future__ import annotations

import json
import os
import re
import statistics
import uuid
from pathlib import Path

from sqlalchemy import create_engine, event, func, select, update
from sqlalchemy.engine import Engine, URL
from sqlalchemy.orm import Session, sessionmaker

from rcpsp.db.models import TERMINAL, Base, Instance, Run, Schedule, Task, utcnow

DB_PATH = Path(__file__).resolve().parent / 'rcpsp.db'
CONFIG_FILE = Path(__file__).resolve().parent / 'config.local.json'
EXAMPLE_FILE = Path(__file__).resolve().parent / 'config.example.json'

_engine: Engine | None = None
_factory: sessionmaker | None = None
OWNER = uuid.uuid4().hex   # 进程身份：worker 只消费本进程创建的实验


def config_path() -> Path:
    """配置文件位置：环境变量 RCPSP_CONFIG 优先，默认 db/config.local.json。"""
    return Path(os.environ.get('RCPSP_CONFIG') or CONFIG_FILE)


def load_config(path=None) -> dict:
    """读取 JSON 配置；文件不存在时返回空字典，交给调用方决定回退策略。"""
    target = Path(path) if path else config_path()
    try:
        data = json.loads(target.read_text(encoding='utf-8'))
    except FileNotFoundError:
        return {}
    except (OSError, ValueError) as exc:
        raise RuntimeError(f'数据库配置无法读取：{target}（{exc}）') from exc
    if not isinstance(data, dict):
        raise RuntimeError(f'数据库配置 {target} 必须是 JSON 对象')
    return data


def url_from_config(config: dict) -> str:
    """把配置转成连接串，兼容两种写法：

    {"url": "mysql+pymysql://user:pass@127.0.0.1:3306/rcpsp?charset=utf8mb4"}
    或 {"driver": ..., "host": ..., "port": ..., "user": ..., "password": ..., "database": ...}
    """
    if not isinstance(config, dict):
        raise RuntimeError('数据库配置必须是 JSON 对象')
    url = str(config.get('url') or '').strip()
    if url:
        return url
    database = str(config.get('database') or '').strip()
    user = str(config.get('user') or config.get('username') or '').strip()
    if not database:
        raise RuntimeError('数据库配置缺少 database（或直接提供 url）')
    if not user:
        raise RuntimeError('数据库配置缺少 user')
    password = str(config.get('password') or '')
    if password in ('CHANGE_ME', '改成你的密码', 'your-password'):
        raise RuntimeError('请先在数据库配置里把 password 改成真实密码')
    try:
        port = int(config['port']) if config.get('port') not in (None, '') else None
    except (TypeError, ValueError) as exc:
        raise RuntimeError('数据库配置里的 port 必须是整数') from exc
    return URL.create(
        drivername=str(config.get('driver') or 'mysql+pymysql'),
        username=user, password=password or None, host=str(config.get('host') or '127.0.0.1'),
        port=port, database=database, query={'charset': str(config.get('charset') or 'utf8mb4')},
    ).render_as_string(hide_password=False)


def default_url() -> str:
    """优先级：环境变量 → 配置文件 → 明确报错（代码里不再内置任何连接串或密码）。"""
    env = os.environ.get('RCPSP_DB_URL')
    if env:
        return env
    config = load_config()
    if config:
        return url_from_config(config)
    raise RuntimeError(
        '未找到数据库配置：请复制 rcpsp/db/config.example.json 为 rcpsp/db/config.local.json 并填写，'
        '或设置环境变量 RCPSP_DB_URL；也可以改用 SQLite：--db rcpsp/db/local.db')


def normalize(target=None) -> str:
    """接受完整 URL，或裸文件路径（--db rcpsp/db/local.db）。"""
    if not target:
        return default_url()
    text = str(target)
    if '://' in text:
        return text
    return 'sqlite:///' + text.replace('\\', '/')


def _attach_sqlite_pragmas(engine: Engine) -> None:
    @event.listens_for(engine, 'connect')
    def _pragmas(dbapi_connection, _record):
        cursor = dbapi_connection.cursor()
        cursor.execute('PRAGMA journal_mode=WAL')
        cursor.execute('PRAGMA foreign_keys=ON')
        cursor.execute('PRAGMA busy_timeout=5000')
        cursor.close()


def _ensure_columns(engine: Engine) -> None:
    """轻量列升级：老库缺列时补上，避免每次改模型都要删库重建。"""
    try:
        if engine.dialect.name == 'sqlite':
            with engine.connect() as conn:
                existing = {row[1] for row in conn.exec_driver_sql('PRAGMA table_info(runs)')}
        else:
            with engine.connect() as conn:
                rows = conn.exec_driver_sql(
                    'SELECT COLUMN_NAME FROM INFORMATION_SCHEMA.COLUMNS '
                    "WHERE TABLE_SCHEMA = DATABASE() AND TABLE_NAME = 'runs'")
                existing = {row[0] for row in rows}
    except Exception:
        return
    if existing and 'owner' not in existing:
        with engine.begin() as conn:
            conn.exec_driver_sql('ALTER TABLE runs ADD COLUMN owner VARCHAR(32) DEFAULT NULL')


def init(target=None, echo: bool = False) -> Engine:
    """Open (or reuse) the database and make sure the schema exists."""
    global _engine, _factory
    url = normalize(target)
    if _engine is not None and str(_engine.url) == url:
        return _engine
    kwargs = dict(echo=echo, future=True)
    if url.startswith('sqlite'):
        kwargs['connect_args'] = {'check_same_thread': False}
    else:
        kwargs['pool_pre_ping'] = True
        kwargs['pool_recycle'] = 3600
    _engine = create_engine(url, **kwargs)
    if _engine.dialect.name == 'sqlite':
        _attach_sqlite_pragmas(_engine)
    Base.metadata.create_all(_engine)
    _ensure_columns(_engine)
    _factory = sessionmaker(bind=_engine, expire_on_commit=False, future=True)
    return _engine


def session() -> Session:
    if _factory is None:
        init()
    return _factory()


def mask_url(url: str) -> str:
    """把连接串里的密码替换为 ***，用于日志与 /api/health。"""
    from sqlalchemy.engine import make_url
    parsed = make_url(url)
    return str(parsed.set(password='***')) if parsed.password else str(parsed)


def db_url(mask: bool = True) -> str:
    """当前连接串；默认隐藏密码，避免出现在 /api/health 或日志里。"""
    if not _engine:
        return mask_url(normalize(None)) if mask else normalize(None)
    url = _engine.url
    if mask and url.password:
        url = url.set(password='***')
    return str(url)


def db_path() -> str:
    """兼容旧调用：返回当前连接描述（密码已隐藏）。"""
    return db_url()


# ── runs / tasks ──────────────────────────────────────────────────────────────

def create_run(kind='benchmark', name='', dataset='', text=None, instance='', algorithms=(),
               seeds=(42,), parameters=None, timeout=30, workers=4) -> dict:
    with session() as s:
        run = Run(id=uuid.uuid4().hex, kind=kind, name=name, dataset=dataset, text=text, instance=instance,
                  algorithms=list(algorithms), seeds=list(seeds) or [42], parameters=parameters or {},
                  timeout=timeout, workers=workers, status='queued', owner=OWNER)
        s.add(run)
        s.commit()
        return run.to_dict()


def add_tasks(run_id: str, specs) -> list:
    """specs: [{instance, algorithm, algorithm_name, seed, parameters, activities, ...}]"""
    with session() as s:
        created = []
        for spec in specs:
            task = Task(id=uuid.uuid4().hex, run_id=run_id, status='queued',
                        instance=spec.get('instance', ''), activities=spec.get('activities'),
                        resources=spec.get('resources'), known_best=spec.get('known_best'),
                        lower_bound=spec.get('lower_bound'), algorithm=spec['algorithm'],
                        algorithm_name=spec.get('algorithm_name', ''), seed=spec.get('seed', 42),
                        parameters=spec.get('parameters') or {})
            s.add(task)
            created.append(task.id)
        s.commit()
        return created


def claim_task() -> dict | None:
    """Atomically take the next queued task (any run in this database).

    不按进程属主过滤：服务重启后队列能被新进程接着消费，卡住的实验不会永久停在半路。
    """
    with session() as s:
        task = s.execute(select(Task).where(Task.status == 'queued')
                         .order_by(Task.created_at, Task.id).limit(1)).scalar_one_or_none()
        if task is None:
            return None
        run = s.get(Run, task.run_id)
        if run is None or run.status == 'cancelled':
            task.status = 'cancelled'
            s.commit()
            return None
        claimed = s.execute(update(Task).where(Task.id == task.id, Task.status == 'queued')
                            .values(status='running', started_at=utcnow())).rowcount
        s.commit()
        if not claimed:
            return None
        s.refresh(task)
        return task.to_dict()


def finish_task(task_id: str, status='completed', starts=None, **fields) -> None:
    with session() as s:
        task = s.get(Task, task_id)
        if task is None or task.status == 'cancelled':   # 已取消的任务不再被 worker 覆盖
            return
        task.status = status
        task.finished_at = utcnow()
        for key, value in fields.items():
            if hasattr(task, key):
                setattr(task, key, value)
        if starts is not None:
            s.merge(Schedule(task_id=task_id, starts=list(starts)))
        s.commit()


def refresh_run(run_id: str) -> dict | None:
    """Roll task states up into the run status; called after every state change."""
    with session() as s:
        run = s.get(Run, run_id)
        if run is None:
            return None
        statuses = [t.status for t in run.tasks]
        if statuses and all(x in TERMINAL for x in statuses):
            if run.status != 'cancelled':
                if all(x == 'failed' for x in statuses):
                    run.status = 'failed'
                else:
                    run.status = 'cancelled' if 'cancelled' in statuses else 'completed'
                run.finished_at = utcnow()
        elif 'running' in statuses and run.status == 'queued':
            run.status = 'running'
            run.started_at = run.started_at or utcnow()
        s.commit()
        return run.to_dict()


def cancel_task(task_id: str) -> bool:
    with session() as s:
        task = s.get(Task, task_id)
        if task is None:
            return False
        if task.status in ('queued', 'running'):
            task.status = 'cancelled'
            task.finished_at = utcnow()
        run_id = task.run_id
        s.commit()
    refresh_run(run_id)
    return True


def get_run(run_id: str, with_tasks: bool = True) -> dict | None:
    with session() as s:
        run = s.get(Run, run_id)
        if run is None:
            return None
        if with_tasks:
            return run.to_dict(True)
        return run.to_dict(False, counts=_task_counts(s, [run_id]).get(run_id, (0, 0)))


def list_runs(limit: int = 50, kind: str | None = None) -> list:
    with session() as s:
        stmt = select(Run).order_by(Run.created_at.desc()).limit(max(1, min(limit, 200)))
        if kind:
            stmt = stmt.where(Run.kind == kind)
        runs = list(s.scalars(stmt))
        counts = _task_counts(s, [run.id for run in runs])
        return [run.to_dict(counts=counts.get(run.id)) for run in runs]


def _task_counts(s, run_ids) -> dict:
    """一次 GROUP BY 算出每个实验的 (done, total)，避免逐行懒加载 task。"""
    if not run_ids:
        return {}
    rows = s.execute(select(Task.run_id, Task.status, func.count())
                     .where(Task.run_id.in_(run_ids))
                     .group_by(Task.run_id, Task.status))
    counts: dict = {}
    for run_id, status, number in rows:
        done, total = counts.get(run_id, (0, 0))
        counts[run_id] = (done + (number if status in TERMINAL else 0), total + number)
    return counts


def solve_tasks(run_ids) -> dict:
    """一次取回若干单次求解实验的任务（创建时每个 run 只有一条 task）。"""
    if not run_ids:
        return {}
    with session() as s:
        tasks = s.scalars(select(Task).where(Task.run_id.in_(run_ids))).all()
        out = {}
        for task in tasks:
            out.setdefault(task.run_id, task.to_dict())
        return out


def recent_solve_tasks(limit: int = 40) -> list:
    """工作台最近几次单次求解，一条 JOIN 查询代替逐 run 拉取。"""
    with session() as s:
        stmt = (select(Task).join(Run, Task.run_id == Run.id)
                .where(Run.kind == 'solve')
                .order_by(Run.created_at.desc())
                .limit(max(1, min(limit, 100))))
        return [task.to_dict() for task in s.scalars(stmt)]


def running_tasks_by_run(run_ids) -> dict:
    """运行中任务的 {run_id: [task_id...]}，一次查询供列表接口合并实时进度。"""
    if not run_ids:
        return {}
    with session() as s:
        rows = s.execute(select(Task.run_id, Task.id)
                         .where(Task.run_id.in_(run_ids), Task.status == 'running'))
        out: dict = {}
        for run_id, task_id in rows:
            out.setdefault(run_id, []).append(task_id)
        return out


def running_task_ids(run_id: str) -> list:
    """取消实验前先记下正在跑的任务，供调用方杀掉对应子进程。"""
    with session() as s:
        return list(s.scalars(select(Task.id).where(Task.run_id == run_id, Task.status == 'running')))


def cancel_run(run_id: str) -> dict | None:
    with session() as s:
        run = s.get(Run, run_id)
        if run is None:
            return None
        run.status = 'cancelled'
        run.finished_at = utcnow()
        s.execute(update(Task).where(Task.run_id == run_id, Task.status.in_(('queued', 'running')))
                  .values(status='cancelled', finished_at=utcnow()))
        s.commit()
        return run.to_dict()


def delete_run(run_id: str) -> bool:
    with session() as s:
        run = s.get(Run, run_id)
        if run is None:
            return False
        s.delete(run)
        s.commit()
        return True


def get_task(task_id: str) -> dict | None:
    with session() as s:
        task = s.get(Task, task_id)
        if task is None:
            return None
        data = task.to_dict()
        data['starts'] = list(task.schedule.starts) if task.schedule else []
        run = s.get(Run, task.run_id)
        if run is not None:
            data['run_kind'] = run.kind
            data['dataset'] = run.dataset
            data['text'] = run.text or ''
            data['run_name'] = run.name
        return data


def run_summary(run_id: str) -> list:
    """Per-algorithm roll-up across instances and seeds (mean / best / worst / stddev)."""
    with session() as s:
        tasks = s.scalars(select(Task).where(Task.run_id == run_id)).all()
    per: dict = {}
    for task in tasks:
        item = per.setdefault(task.algorithm, dict(algorithm=task.algorithm, label=task.algorithm_name or task.algorithm,
                                                   count=0, ok=0, failed=0, hits=0, gaps=[], values=[], seconds=0.0))
        item['count'] += 1
        if task.status == 'completed' and task.makespan is not None:
            item['ok'] += 1
            item['values'].append(task.makespan)
            item['seconds'] += task.elapsed or 0
            if task.gap is not None:
                item['gaps'].append(task.gap)
            if task.known_best and task.makespan == task.known_best:
                item['hits'] += 1
        elif task.status == 'failed':
            item['failed'] += 1
    out = []
    for item in per.values():
        values, gaps = item.pop('values'), item.pop('gaps')
        seconds = item.pop('seconds')
        ok = item['ok']
        out.append(dict(item,
                        avg_makespan=round(sum(values) / ok, 2) if ok else None,
                        best=min(values) if values else None,
                        worst=max(values) if values else None,
                        stddev=round(statistics.pstdev(values), 2) if len(values) > 1 else 0.0,
                        avg_gap=round(sum(gaps) / len(gaps), 2) if gaps else None,
                        avg_time=round(seconds / ok, 2) if ok else 0,
                        total_time=round(seconds, 1)))
    out.sort(key=lambda x: x['avg_gap'] if x['avg_gap'] is not None else 9e9)
    return out


# ── instance registry ─────────────────────────────────────────────────────────

def upsert_instances(rows) -> int:
    with session() as s:
        for row in rows:
            s.merge(Instance(name=row['name'], dataset=row['set'], path=row.get('path', ''),
                            activities=row['activities'], resources=row['resources'],
                            known_best=row.get('known_best'), lower_bound=row.get('lower_bound')))
        s.commit()
        return len(rows)


_NATURAL = re.compile(r'^j(30|60|90|120)(\d{1,2})_(\d{1,2})\.sm$')


def natural_key(name: str):
    """j301_1 < j301_10 < j302_1：按 (参数集, 实例号) 排，避免字符串排序把 j3010 排到 j301 前面。"""
    m = _NATURAL.match(name or '')
    return (int(m.group(2)), int(m.group(3))) if m else (999, 999)


def list_instances(dataset: str | None = None, q: str = '', limit: int = 1000) -> list:
    with session() as s:
        stmt = select(Instance)
        if dataset:
            stmt = stmt.where(Instance.dataset == dataset)
        rows = s.scalars(stmt).all()
    items = [r.to_dict() for r in rows]
    if q:
        needle = q.lower()
        items = [i for i in items if needle in i['name'].lower()]
    items.sort(key=lambda i: natural_key(i['name']))
    return items[:limit]


def instance_stats() -> list:
    with session() as s:
        rows = s.execute(select(Instance.dataset, func.count(), func.sum(Instance.known_best.is_(None)))
                         .group_by(Instance.dataset)).all()
    items = [dict(dataset=d, count=c, missing_best=int(nulls or 0)) for d, c, nulls in rows]
    items.sort(key=lambda x: int(x['dataset'][1:] or 999))   # j30 → j60 → j90 → j120
    return items


def dispose() -> None:
    """释放连接池（Windows 上不先 dispose 就删不掉 db 文件）。"""
    global _engine, _factory
    if _engine is not None:
        _engine.dispose()
    _engine = _factory = None


def reset_orphans() -> int:
    """启动时把上次进程遗留的 running 任务标记为中断；queued 任务保留，由新进程继续消费。"""
    with session() as s:
        rows = s.execute(update(Task).where(Task.status == 'running')
                         .values(status='failed', error='服务重启导致任务中断，请重新提交', finished_at=utcnow())).rowcount
        run_ids = s.scalars(select(Task.run_id).where(Task.status == 'queued').distinct()).all()
        s.commit()
    for run_id in run_ids:
        refresh_run(run_id)
    return rows


def run_text(run_id: str) -> tuple:
    """轻量取回实验的项目文本与数据集标识，供 worker 复现项目。"""
    with session() as s:
        run = s.get(Run, run_id)
        return ((run.text or ''), run.dataset) if run else ('', '')


def pending() -> int:
    """还在排队/运行中的任务数，用于队列上限与前端展示。"""
    with session() as s:
        return s.scalar(select(func.count(Task.id)).where(Task.status.in_(('queued', 'running')))) or 0


def counts() -> dict:
    with session() as s:
        return dict(runs=s.scalar(select(func.count(Run.id))) or 0,
                    tasks=s.scalar(select(func.count(Task.id))) or 0,
                    instances=s.scalar(select(func.count(Instance.name))) or 0,
                    path=db_path())
