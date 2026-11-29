#pragma once
#include "protocol.h"
#include <QtSql>
struct DbConfig {QString driver="QSQLITE",host,database,user,password;int port=5432;bool enabled=false,approved=false,allowSimulation=false;};
Q_DECLARE_METATYPE(DbConfig)
class Storage : public QObject {
 Q_OBJECT
 QSqlDatabase cache,remote;QTimer *pump=nullptr;DbConfig cfg;QString path,lastSuccess;quint64 lost=0;qint64 recordCount=0,pendingCount=0,syncedCount=0;QElapsedTimer retryClock;int retryDelay=0;bool stopping=false,exporting=false;
 bool exec(const QString&);bool ensureRemote();void report(const QString&);bool insertRemote(const QVariantList&);
public:
 explicit Storage(QString directory,QObject*parent=nullptr):QObject(parent),path(directory){}
 ~Storage();
public slots:
 void initialize();void append(Sample);void configure(DbConfig,bool testOnly=false);void synchronize();void exportCsv(QString);void shutdown();
signals:
 void stopped();void log(QString);void accepted(QString,bool);void state(QString,qint64,qint64,QString,quint64);void exported(QString);
};
QString credentialRead(const QString&key);
bool credentialWrite(const QString&key,const QString&password);
QString credentialKey(const DbConfig&);



