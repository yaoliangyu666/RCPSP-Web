-- RCPSP Web 专用数据库与账号（MySQL 9.x，实际端口 3308）
-- 执行方式（任选其一）：
--   E:\My_Sql\mysql-9.2.0-winx64\bin\mysql.exe -uroot -p -P 3308 < db\create_mysql.sql
--   或在 Navicat 里连接本机 3308 端口后执行本文件
--
-- 账号：rcpsp / qyAY4gzIJN7reu5GES   数据库：rcpsp
-- 该密码同时写在 db/config.local.json（不进版本库）；如需更换，改两处即可。

CREATE DATABASE IF NOT EXISTS rcpsp
  CHARACTER SET utf8mb4
  COLLATE utf8mb4_unicode_ci;

CREATE USER IF NOT EXISTS 'rcpsp'@'localhost' IDENTIFIED BY 'qyAY4gzIJN7reu5GES';
CREATE USER IF NOT EXISTS 'rcpsp'@'127.0.0.1' IDENTIFIED BY 'qyAY4gzIJN7reu5GES';

GRANT ALL PRIVILEGES ON rcpsp.* TO 'rcpsp'@'localhost';
GRANT ALL PRIVILEGES ON rcpsp.* TO 'rcpsp'@'127.0.0.1';
FLUSH PRIVILEGES;
