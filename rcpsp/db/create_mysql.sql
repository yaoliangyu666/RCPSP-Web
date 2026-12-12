-- RCPSP Web 专用数据库与账号（MySQL 8/9）
-- 执行前：把下面的 CHANGE_ME 改成你要用的密码，并同步写入 rcpsp/db/config.local.json。
-- 执行方式（任选其一，端口按本机 MySQL 实例调整）：
--   mysql.exe -uroot -p < rcpsp\db\create_mysql.sql
--   或在 Navicat / Workbench 里连接后执行本文件
--
-- 账号：rcpsp   数据库：rcpsp
-- config.local.json 已被 .gitignore 忽略，真实密码只放在那里。

CREATE DATABASE IF NOT EXISTS rcpsp
  CHARACTER SET utf8mb4
  COLLATE utf8mb4_unicode_ci;

CREATE USER IF NOT EXISTS 'rcpsp'@'localhost' IDENTIFIED BY 'CHANGE_ME';
CREATE USER IF NOT EXISTS 'rcpsp'@'127.0.0.1' IDENTIFIED BY 'CHANGE_ME';

-- 已有账号需要改密码时，先执行下面两行（把 CHANGE_ME 换成新密码）：
-- ALTER USER 'rcpsp'@'localhost' IDENTIFIED BY 'CHANGE_ME';
-- ALTER USER 'rcpsp'@'127.0.0.1' IDENTIFIED BY 'CHANGE_ME';

GRANT ALL PRIVILEGES ON rcpsp.* TO 'rcpsp'@'localhost';
GRANT ALL PRIVILEGES ON rcpsp.* TO 'rcpsp'@'127.0.0.1';
FLUSH PRIVILEGES;
