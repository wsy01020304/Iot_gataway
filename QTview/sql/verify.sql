SELECT id,record_uuid,gateway_id,node_id,sequence_no,temperature,humidity,gateway_tick,data_age_ms,received_utc,session_id,simulated,inserted_utc
FROM qt_gateway_observations ORDER BY id DESC;
-- 以下应返回0行：
SELECT record_uuid,COUNT(*) AS copies FROM qt_gateway_observations GROUP BY record_uuid HAVING COUNT(*)>1;
