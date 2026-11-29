#include "storage.h"
#include <memory>
#ifdef Q_OS_WIN
#include <windows.h>
#include <wincred.h>
#endif
QString credentialKey(const DbConfig&c){return "QTGateway/"+QString(QCryptographicHash::hash((c.driver+"|"+c.host+"|"+QString::number(c.port)+"|"+c.database+"|"+c.user).toUtf8(),QCryptographicHash::Sha256).toHex());}
QString credentialRead(const QString&key){
#ifdef Q_OS_WIN
 PCREDENTIALW p=nullptr;if(CredReadW((LPCWSTR)key.utf16(),CRED_TYPE_GENERIC,0,&p)){QString s=QString::fromUtf8((char*)p->CredentialBlob,p->CredentialBlobSize);CredFree(p);return s;}
#else
 Q_UNUSED(key)
#endif
 return {};
}
bool credentialWrite(const QString&key,const QString&password){
#ifdef Q_OS_WIN
 QByteArray b=password.toUtf8();CREDENTIALW c={};c.Type=CRED_TYPE_GENERIC;c.TargetName=(LPWSTR)key.utf16();c.CredentialBlobSize=b.size();c.CredentialBlob=(LPBYTE)b.data();c.Persist=CRED_PERSIST_LOCAL_MACHINE;return CredWriteW(&c,0);
#else
 Q_UNUSED(key) Q_UNUSED(password) return false;
#endif
}
Storage::~Storage(){shutdown();}
bool Storage::exec(const QString&s){QSqlQuery q(cache);if(!q.exec(s)){emit log("本地缓存操作失败（请检查磁盘空间和权限）");return false;}return true;}
void Storage::initialize(){
 QDir().mkpath(path);QString name="cache-"+QUuid::createUuid().toString();cache=QSqlDatabase::addDatabase("QSQLITE",name);cache.setDatabaseName(path+"/observed.sqlite");
 if(!cache.open()){report("写入失败：本地缓存无法打开");return;}
 exec("PRAGMA journal_mode=WAL");exec("PRAGMA synchronous=FULL");exec("PRAGMA max_page_count=131072");exec("PRAGMA journal_size_limit=8388608");exec("CREATE TABLE IF NOT EXISTS cache_meta(name TEXT PRIMARY KEY,value INTEGER NOT NULL)");{QSqlQuery meta(cache);meta.exec("SELECT value FROM cache_meta WHERE name='lost'");if(meta.next())lost=meta.value(0).toULongLong();}
 exec("CREATE TABLE IF NOT EXISTS gateway_observations (id INTEGER PRIMARY KEY AUTOINCREMENT, record_uuid TEXT NOT NULL UNIQUE, gateway_id TEXT NOT NULL, node_id INTEGER NOT NULL, sequence_no INTEGER NOT NULL, temperature REAL NOT NULL, humidity REAL NOT NULL, gateway_tick INTEGER, data_age_ms INTEGER, received_utc TEXT NOT NULL, session_id TEXT NOT NULL, simulated INTEGER NOT NULL, synced INTEGER NOT NULL DEFAULT 0, inserted_utc TEXT NOT NULL DEFAULT (strftime('%Y-%m-%dT%H:%M:%fZ','now')))");
 exec("CREATE INDEX IF NOT EXISTS gateway_pending ON gateway_observations(synced,id)");
 {QSqlQuery counts(cache);if(counts.exec("SELECT count(*),coalesce(sum(synced=0),0),coalesce(sum(synced=1),0) FROM gateway_observations")&&counts.next()){recordCount=counts.value(0).toLongLong();pendingCount=counts.value(1).toLongLong();syncedCount=counts.value(2).toLongLong();}}pump=new QTimer(this);pump->setInterval(100);connect(pump,&QTimer::timeout,this,&Storage::synchronize);pump->start();report("未配置 / 仅本地记录");
}
void Storage::report(const QString&s){ if(cache.isOpen()){QSqlQuery meta(cache);meta.prepare("INSERT OR REPLACE INTO cache_meta(name,value) VALUES('lost',?)");meta.addBindValue(qulonglong(lost));meta.exec();}
 emit state(s,syncedCount,pendingCount,lastSuccess,lost);
}
void Storage::append(Sample s){
 if(stopping){emit accepted(s.id,false);return;}

 if(!cache.isOpen()||recordCount>=1000000){++lost;emit log("严重：本地记录达到容量上限或不可用，新样本未能持久化，丢失计数+1");report("写入失败 / 缓存已满或不可用");emit accepted(s.id,false);return;}
 if(!cache.transaction()){++lost;emit accepted(s.id,false);report("写入失败 / 无法开启缓存事务");return;}
 QSqlQuery q(cache);q.prepare("INSERT OR IGNORE INTO gateway_observations(record_uuid,gateway_id,node_id,sequence_no,temperature,humidity,gateway_tick,data_age_ms,received_utc,session_id,simulated) VALUES(?,?,?,?,?,?,?,?,?,?,?)");
 q.addBindValue(s.id);q.addBindValue(s.gateway);q.addBindValue(s.node);q.addBindValue(qulonglong(s.sequence));q.addBindValue(s.temperature);q.addBindValue(s.humidity);q.addBindValue(s.hasTick?QVariant(qulonglong(s.tick)):QVariant());q.addBindValue(s.hasTick?QVariant(qulonglong(s.age)):QVariant());q.addBindValue(s.received.toUTC().toString(Qt::ISODateWithMs));q.addBindValue(s.session);q.addBindValue(s.simulated?1:0);
 bool ok=q.exec();int added=ok?q.numRowsAffected():0;if(ok)ok=cache.commit();else cache.rollback();if(ok&&added>0){++recordCount;++pendingCount;}
 if(!ok){cache.rollback();++lost;emit log("严重：本地持久化失败，样本未记录，丢失计数+1");}
 emit accepted(s.id,ok);if(!ok)report("写入失败 / 本地缓存");
}
void Storage::configure(DbConfig c,bool testOnly){
 cfg=c;cfg.enabled=false;retryDelay=0;retryClock.invalidate();if(remote.isValid()){QString name=remote.connectionName();remote.close();remote=QSqlDatabase();QSqlDatabase::removeDatabase(name);}
 if(!c.enabled&&!testOnly){report("写入已关闭 / 持续本地记录");return;}if(c.driver!="QSQLITE"&&c.driver!="QPSQL"&&c.driver!="QODBC"){report("未配置 / 不支持的数据库类型");return;}
 if(c.driver!="QSQLITE"&&!c.approved){report("未配置 / 需要确认远端目标及字段范围");return;}
 if(c.database.isEmpty()){report("未配置 / 数据库不能为空");return;}
 cfg=c;report("连接中");bool ok=ensureRemote();report(ok?"正常 / 测试连接成功":"断开 / 连接测试失败（检查驱动、服务器、权限）");
 if(testOnly)cfg.enabled=false;
}
bool Storage::ensureRemote(){
 if(remote.isOpen())return true;
 if(retryClock.isValid()&&retryClock.elapsed()<retryDelay)return false;
 if(!remote.isValid()){
  if(!QSqlDatabase::isDriverAvailable(cfg.driver)){emit log("数据库驱动缺失："+cfg.driver);return false;}
  remote=QSqlDatabase::addDatabase(cfg.driver,"remote-"+QUuid::createUuid().toString());remote.setDatabaseName(cfg.database);remote.setHostName(cfg.host);remote.setPort(cfg.port);remote.setUserName(cfg.user);remote.setPassword(cfg.password);
  if(cfg.driver=="QPSQL")remote.setConnectOptions("connect_timeout=3");
  if(cfg.driver=="QODBC")remote.setConnectOptions("SQL_ATTR_LOGIN_TIMEOUT=3;SQL_ATTR_CONNECTION_TIMEOUT=3");
 }
 if(!remote.open()){retryDelay=qMin(16000,qMax(1000,retryDelay*2));retryClock.restart();emit log("数据库连接失败；详情请检查驱动、目标和授权（不输出含凭据的驱动错误）");return false;}
 if(cfg.driver=="QPSQL"){QSqlQuery q(remote);q.exec("SET statement_timeout = 3000");}if(cfg.driver=="QODBC"){QSqlQuery q(remote);q.exec("SET LOCK_TIMEOUT 3000");}
 return true;
}
bool Storage::insertRemote(const QVariantList&v){
 // Fixed SQL per supported dialect; identifiers never come from user input.
 QString sql="INSERT INTO qt_gateway_observations(record_uuid,gateway_id,node_id,sequence_no,temperature,humidity,gateway_tick,data_age_ms,received_utc,session_id,simulated) VALUES(?,?,?,?,?,?,?,?,?,?,?)";
 if(cfg.driver=="QSQLITE")sql.replace("INSERT INTO","INSERT OR IGNORE INTO");
 else if(cfg.driver=="QPSQL")sql+=" ON CONFLICT(record_uuid) DO NOTHING";
 else {QSqlQuery find(remote);find.prepare("SELECT record_uuid FROM qt_gateway_observations WITH (UPDLOCK,HOLDLOCK) WHERE record_uuid=?");find.addBindValue(v[0]);if(!find.exec())return false;if(find.next())return true;}
 QSqlQuery q(remote);q.prepare(sql);for(const auto&a:v)q.addBindValue(a);return q.exec();
}
void Storage::synchronize(){
 if(stopping||!cache.isOpen())return;
 if(!cfg.enabled){report("未配置或写入已关闭 / 持续本地记录");return;}
 if(!ensureRemote()){report("断开 / 待同步保留在本地");return;}
 QSqlQuery q(cache);q.prepare("SELECT record_uuid,gateway_id,node_id,sequence_no,temperature,humidity,gateway_tick,data_age_ms,received_utc,session_id,simulated FROM gateway_observations WHERE synced=0 AND (simulated=0 OR ?=1) ORDER BY id LIMIT 1");q.addBindValue(cfg.allowSimulation?1:0);
 if(!q.exec()){report("写入失败 / 读取缓存失败");return;}
 QList<QVariantList> rows;while(q.next()){QVariantList v;for(int i=0;i<11;++i)v<<q.value(i);rows<<v;}q.finish();
 if(rows.isEmpty()){report("正常 / 等待新样本");return;}
 if(!remote.transaction()){report("写入失败 / 目标不支持事务");remote.close();return;}
 bool ok=true;for(const auto&v:rows)if(!insertRemote(v)){ok=false;break;}
 if(!ok||!remote.commit()){remote.rollback();remote.close();retryDelay=16000;retryClock.restart();report("写入失败 / 确认独立表已按SQL创建，缓存保留");emit log("数据库事务失败；稍后使用相同UUID重试");return;}
 // Remote committed first: a crash here is safe because record_uuid is UNIQUE.
 if(!cache.transaction()){report("写入失败 / 本地同步确认待重试");return;}
 QSqlQuery mark(cache);mark.prepare("UPDATE gateway_observations SET synced=1 WHERE record_uuid=?");
 for(const auto&v:rows){mark.bindValue(0,v[0]);if(!mark.exec()){ok=false;break;}}
 if(!ok||!cache.commit()){cache.rollback();report("写入失败 / 本地确认待重试");return;}
 pendingCount-=rows.size();syncedCount+=rows.size();lastSuccess=QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs);report("正常");
}
static QString csv(QString s){s.replace('"',"\"\"");return '"'+s+'"';}
static QString writeCsv(const QString&path,const QString&filename){
 QString connection="csv-"+QUuid::createUuid().toString();QString result;
 {
 auto db=QSqlDatabase::addDatabase("QSQLITE",connection);db.setDatabaseName(path+"/observed.sqlite");db.setConnectOptions("QSQLITE_OPEN_READONLY");
 if(!db.open())result="导出失败：无法打开本地记录";
 else {
 QSaveFile f(filename);if(!f.open(QIODevice::WriteOnly))result="导出失败：无法写文件";
 else {
 f.write("\xEF\xBB\xBF");f.write("record_uuid,gateway_id,node_id,sequence_no,temperature_C,humidity_RH,gateway_tick_ms,data_age_ms,pc_received_utc,session_id,simulated,synced\r\n");
 QSqlQuery q(db);bool ok=q.exec("SELECT record_uuid,gateway_id,node_id,sequence_no,temperature,humidity,gateway_tick,data_age_ms,received_utc,session_id,simulated,synced FROM gateway_observations ORDER BY id");
 while(ok&&q.next()){QStringList line;for(int i=0;i<12;++i)line<<csv(q.value(i).toString());ok=f.write((line.join(',')+"\r\n").toUtf8())>=0;}
 if(!ok){f.cancelWriting();result="导出失败：读取或磁盘写入错误";}else result=f.commit()?"CSV已导出：电脑实际观察到的数据":"导出提交失败";
 }
 }db.close();
 }
 QSqlDatabase::removeDatabase(connection);return result;
}
void Storage::exportCsv(QString filename){
 if(exporting){emit exported("已有CSV导出任务，请等待完成");return;}exporting=true;
 auto result=std::make_shared<QString>();QString directory=path;
 auto job=QThread::create([directory,filename,result]{*result=writeCsv(directory,filename);});
 connect(job,&QThread::finished,this,[this,result]{exporting=false;emit exported(*result);});
 connect(job,&QThread::finished,job,&QObject::deleteLater);job->start();
}void Storage::shutdown(){if(stopping)return;stopping=true;if(pump)pump->stop();for(auto db:{remote,cache}){if(db.isValid())db.close();}QString rn=remote.connectionName(),cn=cache.connectionName();remote=QSqlDatabase();cache=QSqlDatabase();if(!rn.isEmpty())QSqlDatabase::removeDatabase(rn);if(!cn.isEmpty())QSqlDatabase::removeDatabase(cn);emit stopped();}







