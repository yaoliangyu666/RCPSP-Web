"""RCPSP Web —— 纯 Python 的项目调度工作台与批量实验平台。

模块划分：
    domain      数据解析（原系统 TXT / PSPLIB .sm）、可行性校验、下界与松弛
    catalog     算法目录、参数定义、请求校验
    instances   PSPLIB 数据集索引与安全读取
    runner      数据库驱动的执行器（worker 领取任务、起子进程、复核写回）
    server      本地 HTTP 服务（工作台 + 测试中心 API）
    solver      单次求解的 CLI 入口（`python -m rcpsp.solver`，stdin/stdout JSON）
    engine      算法实现（SGS、GA 族、第三阶段算法、OR-Tools CP-SAT）
    db          SQLAlchemy 模型、仓储与迁移（默认 MySQL）
"""

__version__ = '2.0.0'
