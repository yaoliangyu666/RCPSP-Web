# 服务器部署（systemd + Caddy）

目标：应用只监听 `127.0.0.1`，由 systemd 常驻，Caddy 负责 HTTPS。日常只需要改一个文件：`deploy/rcpsp.env`。

## 一、只改这一个文件

首次运行部署脚本会自动从 `deploy/rcpsp.env.example` 复制出 `deploy/rcpsp.env`（已 gitignore，权限 600）。常改的只有这些：

| 变量 | 默认值 | 说明 |
|---|---|---|
| `RCPSP_PORT` | `8765` | 应用监听端口，Caddy 会反代到这里 |
| `RCPSP_DB` | `rcpsp/db/local.db` | SQLite 文件（相对项目根目录） |
| `RCPSP_DB_URL` | 空 | 用 MySQL 时填连接串，并注释掉 `RCPSP_DB` |
| `RCPSP_COOKIE_SECURE` | `0` | 走 HTTPS 时脚本会自动改成 `1` |
| `RCPSP_TRUST_PROXY` | `0` | 走 Caddy/nginx 时脚本会自动改成 `1` |

`RCPSP_HOST` 保持 `127.0.0.1`，不要改成 `0.0.0.0`。

## 二、首次部署

```bash
cd /root/data/RCPSP-Web
chmod +x deploy/setup.sh

# 先设置登录密码（如果还没设置）
.venv/bin/python -m rcpsp.auth set-password

# 只启动应用（本机 127.0.0.1:8765）
sudo ./deploy/setup.sh

# 或者同时配置 HTTPS（会写 /etc/caddy/Caddyfile）
sudo ./deploy/setup.sh rcpsp.example.com
```

执行 `setup.sh 域名` 前需要：

1. 域名 A 记录指向本机公网 IP
2. 安全组/防火墙放行 **80、443**
3. 已安装 Caddy：`apt update && apt install -y caddy`

Caddy 首次启动会自动申请证书，日志：

```bash
journalctl -u caddy -f
```

## 三、日常更新

```bash
cd /root/data/RCPSP-Web
git pull
.venv/bin/python -m pip install -r requirements.txt   # 依赖有变化时
sudo systemctl restart rcpsp
```

改了 `deploy/rcpsp.env` 之后：

```bash
sudo ./deploy/setup.sh
```

## 四、常用命令

```bash
systemctl status rcpsp
systemctl restart rcpsp
journalctl -u rcpsp -f
ss -lntp | grep 8765        # 应显示 127.0.0.1:8765

caddy validate --config /etc/caddy/Caddyfile
systemctl reload caddy
```

## 五、日志与排查

日志统一放在 `logs/` 目录（启动时自动创建，部署脚本也会提前建好）：

```bash
tail -f logs/rcpsp-web.log      # 文件日志（5MB × 5 轮转）
journalctl -u rcpsp -f         # systemd / journald
journalctl -u rcpsp --since '10 min ago'
```

- 默认 INFO：启动、登录、任务开始/结束、4xx/5xx、慢于 2 秒的请求
- 排查接口问题：在 `deploy/rcpsp.env` 加 `RCPSP_LOG_LEVEL=DEBUG`，重启服务后会记录每个请求
- 每个响应带 `X-Request-ID`，日志里的 `req=...` 与浏览器 Network 面板一一对应

## 六、常见问题

- **端口被占用**：之前手动 `./start.sh` 的进程还在，先 `pkill -f 'rcpsp.server'` 再跑部署脚本。
- **登录后又跳回登录页**：纯 HTTP 访问时 `RCPSP_COOKIE_SECURE` 必须是 `0`；挂了 HTTPS 再改回 `1`（脚本会自动处理）。
- **Caddy 申请证书失败**：确认 80/443 已放行、DNS 已生效（`dig +short 域名`）；大陆服务器上未备案域名可能被拦截，改用 Cloudflare Tunnel。
- **换域名**：`sudo ./deploy/setup.sh 新域名`，脚本会先备份旧 `/etc/caddy/Caddyfile`。
- **不用 root 跑服务**：部署时加 `SERVICE_USER=你的用户 sudo ./deploy/setup.sh ...`，并确保该用户能读项目目录和 `deploy/rcpsp.env`。
