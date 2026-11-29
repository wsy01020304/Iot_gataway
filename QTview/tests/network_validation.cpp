#include <QtCore>
#include <QtSql>
#include "acquisition.h"
#include "storage.h"
int main(int argc,char**argv){
 QCoreApplication app(argc,argv);qRegisterMetaType<Sample>();qRegisterMetaType<QVector<Sample>>();qRegisterMetaType<DbConfig>();
 QString phase=app.arguments().value(1);QString target=QDir::current().absoluteFilePath("data/NetWork.sqlite");QString cachePath=QDir::current().absoluteFilePath("build/network-validation/cache");
 if(!QFile::exists(target)){qCritical()<<"NetWork must be created first";return 2;}
 if(phase=="replay"){
 auto d=QSqlDatabase::addDatabase("QSQLITE","reset-test-cache");d.setDatabaseName(cachePath+"/observed.sqlite");if(!d.open())return 3;{QSqlQuery q(d);if(!q.exec("UPDATE gateway_observations SET synced=0"))return 4;}d.close();d=QSqlDatabase();QSqlDatabase::removeDatabase("reset-test-cache");
 }
 QFile out("docs/network-"+phase+".txt");if(!out.open(QIODevice::WriteOnly))return 5;
 auto write=[&](QString text){out.write((QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs)+" "+text+"\n").toUtf8());out.flush();};
 QThread thread;auto storage=new Storage(cachePath);storage->moveToThread(&thread);QObject::connect(&thread,&QThread::started,storage,&Storage::initialize);QObject::connect(&thread,&QThread::finished,storage,&QObject::deleteLater);QObject::connect(storage,&Storage::stopped,&thread,&QThread::quit,Qt::DirectConnection);QObject::connect(&thread,&QThread::finished,&app,&QCoreApplication::quit);
 int views=0,fresh=0;QSet<QString> states;QObject::connect(storage,&Storage::log,&app,write);QObject::connect(storage,&Storage::state,&app,[&](QString state,qint64 synced,qint64 pending,QString last,quint64 lost){QString k=state+QString(" synced=%1 pending=%2 lost=%3").arg(synced).arg(pending).arg(lost);if(!states.contains(k)){states.insert(k);write(k+" last="+last);}});
 Acquisition acquisition;QObject::connect(&acquisition,&Acquisition::log,&app,write);QObject::connect(&acquisition,&Acquisition::freshSample,&app,[&](Sample s){++fresh;s.gateway="gateway-1";write(QString("REAL uuid=%1 node=%2 sequence=%3 tick=%4 temp=%5 humidity=%6 age=%7 pc_utc=%8").arg(s.id).arg(s.node).arg(s.sequence).arg(s.tick).arg(s.temperature).arg(s.humidity).arg(s.age).arg(s.received.toString(Qt::ISODateWithMs)));QMetaObject::invokeMethod(storage,"append",Qt::QueuedConnection,Q_ARG(Sample,s));});QObject::connect(&acquisition,&Acquisition::samples,&app,[&](QVector<Sample>){++views;});
 thread.start();DbConfig config;config.enabled=true;config.database=(phase=="offline"||phase=="cached-offline")?cachePath+"/intentionally-missing/target.sqlite":target;QMetaObject::invokeMethod(storage,"configure",Qt::QueuedConnection,Q_ARG(DbConfig,config),Q_ARG(bool,false));
 if(phase=="cached-offline"){
 write("ARCHIVED REAL SAMPLE: replaying original PC observation; not current serial acquisition");
 auto source=QSqlDatabase::addDatabase("QSQLITE","archived-source");source.setConnectOptions("QSQLITE_OPEN_READONLY");source.setDatabaseName("build/hardware-data/observed.sqlite");if(!source.open())return 7;
 {QSqlQuery q(source);if(!q.exec("SELECT record_uuid,gateway_id,node_id,sequence_no,temperature,humidity,gateway_tick,data_age_ms,received_utc,session_id,simulated FROM gateway_observations WHERE simulated=0"))return 8;while(q.next()){Sample s;s.valid=true;s.id=q.value(0).toString();s.gateway=q.value(1).toString();s.node=q.value(2).toInt();s.sequence=q.value(3).toUInt();s.temperature=q.value(4).toDouble();s.humidity=q.value(5).toDouble();s.tick=q.value(6).toUInt();s.age=q.value(7).toUInt();s.received=QDateTime::fromString(q.value(8).toString(),Qt::ISODateWithMs);s.session=q.value(9).toString();QMetaObject::invokeMethod(storage,"append",Qt::QueuedConnection,Q_ARG(Sample,s));write("ARCHIVED REAL uuid="+s.id+" original_pc_utc="+s.received.toString(Qt::ISODateWithMs));++fresh;}}
 source.close();source=QSqlDatabase();QSqlDatabase::removeDatabase("archived-source");
 }
 if(phase=="offline"){SerialConfig serial;serial.port="COM4";acquisition.start(serial);}
 QTimer::singleShot(phase=="offline"?8000:2200,&app,[&]{acquisition.stop();write(QString("FINISH phase=%1 views=%2 fresh=%3").arg(phase).arg(views).arg(fresh));QMetaObject::invokeMethod(storage,"shutdown",Qt::QueuedConnection);});
 int rc=app.exec();thread.wait(5000);return phase=="offline"&&(views<5||fresh<1)?6:rc;
}

