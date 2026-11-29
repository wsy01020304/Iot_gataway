#include <QtTest>
#include "storage.h"
class StorageTest:public QObject{
 Q_OBJECT
private slots:
 void rejectUnapproved(){QTemporaryDir dir;Storage store(dir.path());store.initialize();QSignalSpy states(&store,&Storage::state);DbConfig c;c.driver="QODBC";c.enabled=true;c.approved=false;c.database="MUST-NOT-CONNECT";store.configure(c);store.synchronize();QVERIFY(states.last()[0].toString().contains("未配置"));}
 void durableRetryAndIdempotency(){
  QTemporaryDir dir;QVERIFY(dir.isValid());QString target=dir.path()+"/target.sqlite";
  QString name="verification";auto db=QSqlDatabase::addDatabase("QSQLITE",name);db.setDatabaseName(target);QVERIFY(db.open());
  QFile f("sql/sqlite.sql");QVERIFY(f.open(QIODevice::ReadOnly));auto ddl=QString::fromUtf8(f.readAll());QSqlQuery q(db);for(auto statement:ddl.split(';'))if(!statement.trimmed().isEmpty())QVERIFY2(q.exec(statement),qPrintable(q.lastError().text()));
  Sample s;s.valid=true;s.node=42;s.sequence=1;s.tick=2000;s.temperature=-12.3;s.humidity=100;s.received=QDateTime::currentDateTimeUtc();s.session="TEST-ONLY";s.gateway="TEST-ONLY";s.id="TEST-STABLE-UUID";s.simulated=true;
  {Storage store(dir.path()+"/cache");store.initialize();QSignalSpy spy(&store,&Storage::accepted);store.append(s);store.append(s);QCOMPARE(spy.count(),2);QSignalSpy exported(&store,&Storage::exported);store.exportCsv(dir.path()+"/data.csv");QTRY_COMPARE(exported.count(),1);QFile csv(dir.path()+"/data.csv");QVERIFY(csv.open(QIODevice::ReadOnly));QCOMPARE(csv.readAll().count('\n'),2);store.shutdown();}
  {Storage store(dir.path()+"/cache");store.initialize();DbConfig c;c.enabled=true;c.allowSimulation=true;c.database=dir.path()+"/missing/target.sqlite";store.configure(c);store.synchronize(); // disconnected destination leaves durable record
   c.database=target;store.configure(c);store.synchronize();QVERIFY(q.exec("SELECT count(*),min(temperature),min(node_id),min(sequence_no),min(received_utc) FROM qt_gateway_observations"));QVERIFY(q.next());QCOMPARE(q.value(0).toInt(),1);QCOMPARE(q.value(1).toDouble(),-12.3);QCOMPARE(q.value(2).toInt(),42);QCOMPARE(q.value(3).toInt(),1);QCOMPARE(q.value(4).toString(),s.received.toString(Qt::ISODateWithMs));q.finish();
   // Replay same UUID with remote commit already present but local confirmation absent.
   QString cn="local-verify";auto local=QSqlDatabase::addDatabase("QSQLITE",cn);local.setDatabaseName(dir.path()+"/cache/observed.sqlite");QVERIFY(local.open());QSqlQuery l(local);QVERIFY(l.exec("UPDATE gateway_observations SET synced=0"));store.synchronize();QVERIFY(q.exec("SELECT count(*) FROM qt_gateway_observations"));QVERIFY(q.next());QCOMPARE(q.value(0).toInt(),1);QVERIFY(l.exec("SELECT synced FROM gateway_observations"));QVERIFY(l.next());QCOMPARE(l.value(0).toInt(),1);l.finish();q.finish();local.close();l=QSqlQuery();local=QSqlDatabase();QSqlDatabase::removeDatabase(cn);store.shutdown();}
 q=QSqlQuery();db.close();db=QSqlDatabase();QSqlDatabase::removeDatabase(name);
 }
};
QTEST_GUILESS_MAIN(StorageTest)
#include "storage_test.moc"




