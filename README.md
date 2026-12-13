# RCPSP Web

资源受限项目调度（RCPSP）的本地 Web 工作台。算法引擎全部用纯 Python 重写，不依赖 Qt / MSVC / CMake；默认把实验、任务和调度结果写入 MySQL，重启不丢。

## 功能

- **调度工作台**：加载 TXT / PSPLIB `.sm` 项目，选择 16 个算法之一（含 OR-Tools CP-SAT），查看甘特图、资源占用和活动明细；求解过程显示代数进度与预计剩余时间。
- **测试中心**：实例 × 算法 × 种子批量实验，落库保存；支持实验记录、详情、实例库、CSV 导出和取消。
- **项目数据**：前驱关系图、资源概览、原始文本编辑，三者共用同一个校验/预览。
- **运行历史 / 最近求解**：一键恢复此前的项目、结果和甘特图。

## 快速开始

要求 Python 3.10+。Windows 与 Linux / macOS 各有一套脚本，安装/启动做的事完全一样。

### Windows

```bat
安装依赖.cmd
启动Web.cmd
```

### Linux / macOS

```bash
chmod +x install.sh start.sh      # 仅首次；仓库已记录可执行位时可直接运行
./install.sh
./start.sh
```

没有图形界面（SSH / 服务器）时脚本不会尝试打开浏览器，也可以显式关闭：`NO_OPEN=1 ./start.sh`。

常用环境变量：

- `RCPSP_PORT=9000`：换端口（默认 8765）
- `RCPSP_HOST=0.0.0.0`：允许局域网访问（默认只监听 127.0.0.1，注意防火墙）
- `RCPSP_PSPLIB=/path/to/psplib`：PSPLIB 数据集根目录

### 手动启动

```bat
.venv\Scripts\python.exe -m rcpsp.server --port 8765 --open
```

```bash
.venv/bin/python -m rcpsp.server --port 8765 --open
```

`--workers 8` 可提高并发求解数；端口冲突时换一个 `--port`；`--host 0.0.0.0` 可让局域网访问。

## 数据库配置

复制 `rcpsp/db/config.example.json` 为 `rcpsp/db/config.local.json`，填写连接信息：

```json
{
  "host": "127.0.0.1",
  "port": 3308,
  "user": "rcpsp",
  "password": "你的密码",
  "database": "rcpsp",
  "charset": "utf8mb4"
}
```

也支持单行 `{"url": "mysql+pymysql://用户:密码@主机:端口/库"}`。优先级：环境变量 `RCPSP_DB_URL` → 配置文件（可用 `RCPSP_CONFIG` 指定路径）→ 明确报错。代码里不内置任何地址或密码。

首次建库执行 `rcpsp/db/create_mysql.sql`（先把 `CHANGE_ME` 改成真实密码），再运行：

```bat
.venv\Scripts\python.exe -m rcpsp.db.migrate
```

想用 SQLite：`python -m rcpsp.server --db rcpsp/db/local.db`。

## 验证

```bat
.venv\Scripts\python.exe -m unittest discover -s tests -v
node --check static\app.js
node --check static\testcenter.js
.venv\Scripts\python.exe scripts\check_ui.py
python scripts\smoke_api.py
```

Linux / macOS 把 `.venv\Scripts\python.exe` 换成 `.venv/bin/python`、路径分隔符换成 `/` 即可（CI 的 Ubuntu 配置见 `.github/workflows/ci.yml`）。

`tests` 覆盖解析、引擎可复现性、数据库状态机、取消保护、HTTP 接口、静态 ETag 和历史持久化；`check_ui.py` 检查 JS 引用的 DOM id 是否都存在；`smoke_api.py` 做一轮接口冒烟。

## 目录

```text
rcpsp/
  server.py         HTTP 服务与路由
  runner.py         任务领取、子进程求解、进度监听
  solver.py         求解子进程入口
  domain.py         TXT / PSPLIB 解析与结果复核
  catalog.py        算法与参数定义
  progress.py       子进程 → runner 的进度文件
  engine/           各算法实现
  db/               模型、仓储、迁移、建库脚本
static/             前端（原生 HTML/CSS/JS）
scripts/            接口冒烟与 UI 静态检查
tests/              单元与接口测试
```

## 注意

- OR-Tools CP-SAT 需要额外安装 `ortools`；未安装时该选项自动禁用，其余 15 个算法只用标准库。
- 工期下界只是参考；只有 CP-SAT 返回 `optimal` 才代表已证明最优。
- 服务默认只监听 `127.0.0.1`；日志写入 `rcpsp-web.log`（自动轮转，已 gitignore）。
- 完整 PSPLIB 数据集不在仓库里：Windows 会自动探测本机目录，Linux / macOS 请把数据集根目录通过 `RCPSP_PSPLIB` 传进去，再到「实例库」点「重新扫描目录并入库」。
- 更细的使用说明见 [使用说明.md](使用说明.md)，变更记录见 [验证记录.md](验证记录.md)。
