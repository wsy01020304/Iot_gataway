-- PostgreSQL：由 Navicat 在确认的目标库执行。无 DROP / ALTER。
CREATE TABLE IF NOT EXISTS qt_gateway_observations (
 id BIGSERIAL PRIMARY KEY,
 record_uuid VARCHAR(36) NOT NULL UNIQUE,
 gateway_id VARCHAR(80) NOT NULL,
 node_id INTEGER NOT NULL,
 sequence_no BIGINT NOT NULL,
 temperature DOUBLE PRECISION NOT NULL,
 humidity DOUBLE PRECISION NOT NULL,
 gateway_tick BIGINT,
 data_age_ms BIGINT,
 received_utc TIMESTAMPTZ NOT NULL,
 session_id VARCHAR(36) NOT NULL,
 simulated INTEGER NOT NULL,
 inserted_utc TIMESTAMPTZ NOT NULL DEFAULT CURRENT_TIMESTAMP
);
CREATE INDEX IF NOT EXISTS qt_gateway_node_time ON qt_gateway_observations(gateway_id,node_id,received_utc);
