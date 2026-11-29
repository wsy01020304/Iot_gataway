#include <QtTest>
#include <QtSerialBus>
#include <QtSerialPort>
class HardwareTest:public QObject{
 Q_OBJECT
private slots:
 void timeoutAndException(){
  QModbusRtuSerialMaster c;c.setConnectionParameter(QModbusDevice::SerialPortNameParameter,"COM4");c.setConnectionParameter(QModbusDevice::SerialBaudRateParameter,115200);c.setConnectionParameter(QModbusDevice::SerialDataBitsParameter,QSerialPort::Data8);c.setConnectionParameter(QModbusDevice::SerialParityParameter,QSerialPort::NoParity);c.setConnectionParameter(QModbusDevice::SerialStopBitsParameter,QSerialPort::OneStop);c.setTimeout(200);c.setNumberOfRetries(0);c.setInterFrameDelay(4000);QVERIFY2(c.connectDevice(),qPrintable(c.errorString()));QTRY_COMPARE(c.state(),QModbusDevice::ConnectedState);
  auto noReply=c.sendReadRequest(QModbusDataUnit(QModbusDataUnit::HoldingRegisters,0,1),247);QVERIFY(noReply);QSignalSpy wait(noReply,&QModbusReply::finished);QVERIFY(wait.wait(1000));QCOMPARE(noReply->error(),QModbusDevice::TimeoutError);delete noReply;
  QTest::qWait(10);auto bad=c.sendReadRequest(QModbusDataUnit(QModbusDataUnit::HoldingRegisters,600,1),1);QVERIFY(bad);QSignalSpy done(bad,&QModbusReply::finished);QVERIFY(done.wait(1000));QCOMPARE(bad->error(),QModbusDevice::ProtocolError);QCOMPARE(int(bad->rawResult().exceptionCode()),2);delete bad;c.disconnectDevice();
 }
};
QTEST_GUILESS_MAIN(HardwareTest)
#include "hardware_test.moc"
