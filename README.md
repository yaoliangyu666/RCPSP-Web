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
windows\安装依赖.cmd
windows\设置登录密码.cmd
windows\启动Web.cmd
```

也可以直接打开 `windows\` 文件夹双击对应脚本；更细的 Windows 说明见 [windows/快速开始.txt](windows/快速开始.txt)。

### Linux / macOS

```bash
chmod +x install.sh start.sh      # 仅首次；仓库已记录可执行位时可直接运行
./install.sh
.venv/bin/python -m rcpsp.auth set-password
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

## 登录与访问控制

工作台是单用户模式：除登录页和 `/api/health` 外，所有页面与接口都要求登录。

- **设置/重置密码**：`windows\设置登录密码.cmd`（Windows）或 `.venv/bin/python -m rcpsp.auth set-password`（Linux / macOS）。密码用 scrypt 加盐哈希，只把哈希写进 `rcpsp/auth.local.json`（已 gitignore，POSIX 下权限 0600），仓库和日志里都没有明文。
- **没有配置文件会拒绝启动**，避免误开一个无密码的实例；改完密码需要重启服务生效。
- **会话**：随机 256 位令牌，Cookie 为 `HttpOnly` + `SameSite=Strict`，12 小时后过期；服务重启后需要重新登录。HTTPS 反向代理下设置 `RCPSP_COOKIE_SECURE=1` 让 Cookie 带 `Secure`。
- **防暴力尝试**：同一 IP 10 分钟内失败 5 次、或整个服务失败 30 次后临时锁定；失败响应额外延迟 0.5 秒，错误信息不区分账号还是密码错误。
- **CSRF**：写操作校验 `Origin` 与 `Host` 同源，配合 `SameSite=Strict`；登录后的跳转目标只接受站内路径。
- 对外暴露时建议放在 HTTPS 反向代理或 SSH 隧道后面；服务默认只监听 `127.0.0.1`。

## 日志与排查

- **文件日志**：`logs/rcpsp-web.log`（目录不存在时自动创建，5 MB × 5 轮转，目录已 gitignore），默认 INFO
- **systemd**：同时输出到 journald，`journalctl -u rcpsp -f`
- **请求日志**：4xx/5xx 和超过 2 秒的请求记录为 WARNING；设 `RCPSP_LOG_LEVEL=DEBUG` 记录每个请求
- **请求 ID**：每个响应带 `X-Request-ID`，日志里的 `req=...` 可与浏览器 Network 面板对应
- `RCPSP_LOG_FILE` 指定日志路径，`RCPSP_LOG_STDERR=1` 强制输出到终端

## 服务器部署（systemd + Caddy）

仓库带了一套 `deploy/` 模板：应用只监听 `127.0.0.1`，systemd 常驻，Caddy 自动 HTTPS。日常只需要改 `deploy/rcpsp.env`（端口、SQLite/MySQL、Cookie/代理开关），然后重跑部署脚本。

```bash
.venv/bin/python -m rcpsp.auth set-password
sudo ./deploy/setup.sh                  # 仅本机 127.0.0.1:8765
sudo ./deploy/setup.sh 你的域名          # 同时配置 Caddy 自动 HTTPS
```

细节、前置条件和排错见 [deploy/README.md](deploy/README.md)。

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
python scripts\smoke_api.py --user admin --password 你的密码
```

Linux / macOS 把 `.venv\Scripts\python.exe` 换成 `.venv/bin/python`、路径分隔符换成 `/` 即可（CI 的 Ubuntu 配置见 `.github/workflows/ci.yml`）。

`tests` 覆盖解析、引擎可复现性、数据库状态机、取消保护、HTTP 接口、静态 ETag 和历史持久化；`check_ui.py` 检查 JS 引用的 DOM id 是否都存在；`smoke_api.py` 做一轮接口冒烟。

## 目录

```text
windows/            Windows 一键脚本与快速开始
docs/               使用说明与验证记录
deploy/             systemd + Caddy 部署模板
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
examples/           原工程数据 + 完整 PSPLIB 实例与已知最优表
tests/              单元与接口测试
```

## 注意

- OR-Tools CP-SAT 需要额外安装 `ortools`；未安装时该选项自动禁用，其余 15 个算法只用标准库。
- 工期下界只是参考；只有 CP-SAT 返回 `optimal` 才代表已证明最优。
- 服务默认只监听 `127.0.0.1`；日志写入 `logs/rcpsp-web.log`（自动轮转，目录已 gitignore）。
- 完整 PSPLIB 数据集（2040 个基准实例）随仓库放在 `examples/psplib/`；要换成外部数据集，用 `RCPSP_PSPLIB` 指向包含 `30task/` 等目录的根路径，再到「实例库」点「重新扫描目录并入库」。
- 更细的使用说明见 [docs/使用说明.md](docs/使用说明.md)，变更记录见 [docs/验证记录.md](docs/验证记录.md)。
