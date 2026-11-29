-- SQL Server（ODBC）：在已确认的独立数据库执行。
IF OBJECT_ID('dbo.qt_gateway_observations','U') IS NULL
BEGIN
 CREATE TABLE dbo.qt_gateway_observations (
 id BIGINT IDENTITY PRIMARY KEY,
 record_uuid VARCHAR(36) NOT NULL UNIQUE,
 gateway_id NVARCHAR(80) NOT NULL,
 node_id INT NOT NULL,
 sequence_no BIGINT NOT NULL,
 temperature FLOAT NOT NULL,
 humidity FLOAT NOT NULL,
 gateway_tick BIGINT NULL,
 data_age_ms BIGINT NULL,
 received_utc DATETIMEOFFSET(3) NOT NULL,
 session_id VARCHAR(36) NOT NULL,
 simulated INT NOT NULL,
 inserted_utc DATETIMEOFFSET(3) NOT NULL DEFAULT SYSUTCDATETIME()
 );
 CREATE INDEX qt_gateway_node_time ON dbo.qt_gateway_observations(gateway_id,node_id,received_utc);
END;
