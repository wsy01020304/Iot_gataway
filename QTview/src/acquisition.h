#pragma once
#include "protocol.h"
#include <QtSerialBus/QModbusReply>
#include <QtSerialPort/QSerialPort>
#if QT_VERSION >= QT_VERSION_CHECK(6,0,0)
#include <QtSerialBus/QModbusRtuSerialClient>
using RtuClient=QModbusRtuSerialClient;
#else
#include <QtSerialBus/QModbusRtuSerialMaster>
using RtuClient=QModbusRtuSerialMaster;
#endif
struct SerialConfig {QString port;int baud=115200,slave=1,interval=200,timeout=500;bool reconnect=true,simulation=false;};
class Acquisition : public QObject {
 Q_OBJECT
 RtuClient *client=nullptr;QPointer<QModbusReply> pending;
 QTimer timer,retry;SerialConfig cfg;bool wanted=false;int step=0,mode=0,failures=0,backoff=1,cycle=0,generation=0;
 QElapsedTimer elapsed,cycleTime;SampleTracker tracker;GatewayClock clock;QString session;quint16 boot=0;bool haveBoot=false;
 void open();void schedule(int ms);void request();void finish(QModbusReply*,int,int);void accept(QVector<Sample>);void lost(QString);void simulate();
public:
 explicit Acquisition(QObject*parent=nullptr);
 void start(const SerialConfig&);void stop();
signals:
 void samples(QVector<Sample>);void freshSample(Sample);void status(QString);void log(QString);void registers(int,QVector<quint16>);void baseStatus(QVector<quint16>);void epoch(QString);
};
Q_DECLARE_METATYPE(QVector<Sample>)
