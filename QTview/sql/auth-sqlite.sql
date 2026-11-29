-- NetWork 本机应用账号；不保存明文密码。测试账号仅进入临时库。
CREATE TABLE IF NOT EXISTS gateway_users (
 id INTEGER PRIMARY KEY AUTOINCREMENT,
 username TEXT NOT NULL UNIQUE,
 password_hash BLOB NOT NULL,
 salt BLOB NOT NULL,
 algorithm TEXT NOT NULL DEFAULT 'PBKDF2-SHA256',
 iterations INTEGER NOT NULL,
 created_utc TEXT NOT NULL,
 last_login_utc TEXT,
 failed_attempts INTEGER NOT NULL DEFAULT 0,
 locked_until_ms INTEGER NOT NULL DEFAULT 0
);
