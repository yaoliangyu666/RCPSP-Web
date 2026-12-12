"""SQLAlchemy models for persisted runs, tasks and schedules.

设计要点：
- 一次「实验」= Run；Run 下按 实例 × 算法 × 种子 展开成若干 Task（工作台单次求解就是只含一个 Task 的 Run）。
- Task 只存指标与参数，完整调度（starts）单独放 Schedule 表，避免结果表膨胀；资源占用曲线由前端按 starts 重算。
- 时间统一存 UTC，读取时由前端按本地时区显示。
"""
from __future__ import annotations

from datetime import datetime, timezone

from sqlalchemy import JSON, DateTime, Float, ForeignKey, Index, Integer, String, Text
from sqlalchemy.orm import DeclarativeBase, Mapped, mapped_column, relationship

TERMINAL = ('completed', 'failed', 'cancelled')


def downsample(values, limit: int = 60) -> list:
    """把收敛曲线压到不超过 limit 个点，保留首尾与最值，接口体积降一个数量级。"""
    data = list(values or [])
    if len(data) <= limit:
        return data
    picks = {round(i * (len(data) - 1) / (limit - 1)) for i in range(limit)}
    picks.add(data.index(min(data)))
    picks.add(data.index(max(data)))
    return [data[i] for i in sorted(picks)]


def utcnow() -> datetime:
    return datetime.now(timezone.utc)


def epoch(value: datetime | None) -> float | None:
    """数据库读出的时间是 naive UTC（MySQL/SQLite 都不保存时区），
    直接 .timestamp() 会按本地时区解释，导致时间显示和运行耗时整体偏移。"""
    if value is None:
        return None
    if value.tzinfo is None:
        value = value.replace(tzinfo=timezone.utc)
    return value.timestamp()


class Base(DeclarativeBase):
    pass


class Run(Base):
    """一次求解实验：工作台单次求解（kind=solve）或测试中心批量跑批（kind=benchmark）。"""
    __tablename__ = 'runs'

    id: Mapped[str] = mapped_column(String(32), primary_key=True)
    kind: Mapped[str] = mapped_column(String(16), default='benchmark')
    name: Mapped[str] = mapped_column(String(120), default='')
    # dataset 为 j30/j60/j90/j120 时实例文本从磁盘按名字读取；内联实验把文本存在 text 里
    dataset: Mapped[str] = mapped_column(String(16), default='')
    text: Mapped[str | None] = mapped_column(Text, nullable=True)
    instance: Mapped[str] = mapped_column(String(120), default='')
    algorithms: Mapped[list] = mapped_column(JSON, default=list)
    seeds: Mapped[list] = mapped_column(JSON, default=list)
    parameters: Mapped[dict] = mapped_column(JSON, default=dict)
    timeout: Mapped[int] = mapped_column(Integer, default=30)
    workers: Mapped[int] = mapped_column(Integer, default=4)
    # 哪个服务进程创建的实验：worker 只领取自己 owner 的任务，避免多开服务时互相抢活
    owner: Mapped[str] = mapped_column(String(32), default='', index=True)
    status: Mapped[str] = mapped_column(String(16), default='queued')
    error: Mapped[str | None] = mapped_column(Text, nullable=True)
    created_at: Mapped[datetime] = mapped_column(DateTime(timezone=True), default=utcnow)
    started_at: Mapped[datetime | None] = mapped_column(DateTime(timezone=True), nullable=True)
    finished_at: Mapped[datetime | None] = mapped_column(DateTime(timezone=True), nullable=True)

    tasks: Mapped[list[Task]] = relationship(back_populates='run', cascade='all, delete-orphan')

    def to_dict(self, with_tasks: bool = False, counts=None) -> dict:
        """counts=(done, total) 可由调用方用聚合查询给出，避免为统计懒加载全部 task。"""
        if counts is None:
            done = sum(1 for t in self.tasks if t.status in TERMINAL)
            total = len(self.tasks)
        else:
            done, total = counts
        out = dict(id=self.id, kind=self.kind, name=self.name, dataset=self.dataset,
                   instance=self.instance, algorithms=self.algorithms or [], seeds=self.seeds or [],
                   parameters=self.parameters or {}, timeout=self.timeout, workers=self.workers,
                   status=self.status, error=self.error,
                   created=epoch(self.created_at), started=epoch(self.started_at),
                   finished=epoch(self.finished_at),
                   total=total, done=done)
        if with_tasks:
            out['text'] = self.text or ''
            out['tasks'] = [t.to_dict() for t in self.tasks]
        return out


class Task(Base):
    """一格实验单元：run × instance × algorithm × seed。"""
    __tablename__ = 'tasks'
    __table_args__ = (Index('ix_tasks_run_status', 'run_id', 'status'),)

    id: Mapped[str] = mapped_column(String(32), primary_key=True)
    run_id: Mapped[str] = mapped_column(ForeignKey('runs.id', ondelete='CASCADE'), index=True)
    instance: Mapped[str] = mapped_column(String(120), default='')
    activities: Mapped[int | None] = mapped_column(Integer, nullable=True)
    resources: Mapped[int | None] = mapped_column(Integer, nullable=True)
    known_best: Mapped[int | None] = mapped_column(Integer, nullable=True)
    lower_bound: Mapped[int | None] = mapped_column(Integer, nullable=True)
    algorithm: Mapped[str] = mapped_column(String(40))
    algorithm_name: Mapped[str] = mapped_column(String(80), default='')
    seed: Mapped[int] = mapped_column(Integer, default=42)
    parameters: Mapped[dict] = mapped_column(JSON, default=dict)
    status: Mapped[str] = mapped_column(String(16), default='queued')
    makespan: Mapped[int | None] = mapped_column(Integer, nullable=True)
    solver_status: Mapped[str | None] = mapped_column(String(16), nullable=True)
    solver_bound: Mapped[int | None] = mapped_column(Integer, nullable=True)
    gap: Mapped[float | None] = mapped_column(Float, nullable=True)
    elapsed: Mapped[float | None] = mapped_column(Float, nullable=True)
    curve: Mapped[list | None] = mapped_column(JSON, nullable=True)
    error: Mapped[str | None] = mapped_column(Text, nullable=True)
    created_at: Mapped[datetime] = mapped_column(DateTime(timezone=True), default=utcnow)
    started_at: Mapped[datetime | None] = mapped_column(DateTime(timezone=True), nullable=True)
    finished_at: Mapped[datetime | None] = mapped_column(DateTime(timezone=True), nullable=True)

    run: Mapped[Run] = relationship(back_populates='tasks')
    schedule: Mapped[Schedule | None] = relationship(back_populates='task', cascade='all, delete-orphan',
                                                     lazy='joined', uselist=False)

    def to_dict(self) -> dict:
        return dict(id=self.id, run_id=self.run_id, instance=self.instance, activities=self.activities,
                    resources=self.resources, known_best=self.known_best, lower_bound=self.lower_bound,
                    algorithm=self.algorithm, label=self.algorithm_name or self.algorithm,
                    seed=self.seed, parameters=self.parameters or {}, status=self.status,
                    makespan=self.makespan, solver_status=self.solver_status, solver_bound=self.solver_bound,
                    gap=self.gap, elapsed=self.elapsed, curve=downsample(self.curve), error=self.error,
                    created=epoch(self.created_at), started=epoch(self.started_at),
                    finished=epoch(self.finished_at))


class Schedule(Base):
    """完整调度方案（活动开始时间），用于从历史记录还原甘特图。"""
    __tablename__ = 'schedules'

    task_id: Mapped[str] = mapped_column(ForeignKey('tasks.id', ondelete='CASCADE'), primary_key=True)
    starts: Mapped[list] = mapped_column(JSON, default=list)

    task: Mapped[Task] = relationship(back_populates='schedule')


class Instance(Base):
    """PSPLIB 实例登记表：扫描目录后入库，测试中心按它筛选实例，也便于后续维护。"""
    __tablename__ = 'instances'
    __table_args__ = (Index('ix_instances_set_name', 'dataset', 'name', unique=True),)

    name: Mapped[str] = mapped_column(String(120), primary_key=True)
    dataset: Mapped[str] = mapped_column(String(16), index=True)
    path: Mapped[str] = mapped_column(String(400), default='')
    activities: Mapped[int] = mapped_column(Integer, default=0)
    resources: Mapped[int] = mapped_column(Integer, default=0)
    known_best: Mapped[int | None] = mapped_column(Integer, nullable=True)
    lower_bound: Mapped[int | None] = mapped_column(Integer, nullable=True)
    indexed_at: Mapped[datetime] = mapped_column(DateTime(timezone=True), default=utcnow)

    def to_dict(self) -> dict:
        return dict(name=self.name, set=self.dataset, activities=self.activities, resources=self.resources,
                    known_best=self.known_best, lower_bound=self.lower_bound, path=self.path,
                    indexed=epoch(self.indexed_at))
