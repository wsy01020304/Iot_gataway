-- SQLite：在新建独立本地目标文件中执行，勿使用缓存文件 observed.sqlite。
CREATE TABLE IF NOT EXISTS qt_gateway_observations (
 id INTEGER PRIMARY KEY AUTOINCREMENT,
 record_uuid TEXT NOT NULL UNIQUE,
 gateway_id TEXT NOT NULL,
 node_id INTEGER NOT NULL,
 sequence_no INTEGER NOT NULL,
 temperature REAL NOT NULL,
 humidity REAL NOT NULL,
 gateway_tick INTEGER,
 data_age_ms INTEGER,
 received_utc TEXT NOT NULL,
 session_id TEXT NOT NULL,
 simulated INTEGER NOT NULL,
 inserted_utc TEXT NOT NULL DEFAULT (strftime('%Y-%m-%dT%H:%M:%fZ','now'))
);
CREATE INDEX IF NOT EXISTS qt_gateway_node_time ON qt_gateway_observations(gateway_id,node_id,received_utc);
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
