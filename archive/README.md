# archive —— 历史存档（不参与运行）

这里的文件都**不再被代码引用**，仅为可追溯性保留。确认不再需要时可以整体删除。

## legacy-cpp/

原 Qt/C++ 版算法引擎与构建脚本：`engine/bridge.cpp`、`engine/legacy/*.cpp|h`、
`build_engine.ps1`。算法已全部用纯 Python 重写（`rcpsp/engine/`），这些代码用于
对照原实现的行为差异，参考价值大于运行价值。

## legacy-sqlite/

`rcpsp-sqlite-backup.db`：切换到 MySQL 之前的 SQLite 数据库快照
（3 个实验 / 45 个任务 / 2040 条实例登记），确认 MySQL 数据无误后即可删除。

## maintenance/

一次性维护产物，与业务无关：

- `acl-backup-*.json(.ps1)` —— 某个 ACL 修复工具生成的权限备份与修复脚本
- `acl-report-*.jsonl` —— 同一工具的执行日志

删除即可，不影响项目。