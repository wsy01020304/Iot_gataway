SELECT sqlite_version() AS database_version;
SELECT id,username,algorithm,iterations,length(password_hash) AS hash_bytes,length(salt) AS salt_bytes,created_utc,last_login_utc FROM gateway_users;
SELECT id,node_id,sequence_no,temperature,humidity,gateway_tick,data_age_ms,received_utc,simulated FROM qt_gateway_observations ORDER BY id DESC;
SELECT count(*) AS rows,count(DISTINCT record_uuid) AS unique_records FROM qt_gateway_observations;
