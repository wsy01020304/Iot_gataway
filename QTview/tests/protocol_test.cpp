#include <QtTest>
#include "protocol.h"
class ProtocolTest : public QObject {
 Q_OBJECT
private slots:
 void words() { QCOMPARE(join32(0x1234,0xabcd),quint32(0x1234abcd)); }
 void slotDecoding() { QVector<quint16> r(80); auto a=decodeSlots(r); QCOMPARE(a.size(),0); r[0]=1;r[1]=42;r[2]=quint16(qint16(-400));r[3]=1000;r[5]=1;r[6]=0xffff;r[7]=0xfff0; a=decodeSlots(r); QCOMPARE(a.size(),1);QCOMPARE(a[0].node,42);QCOMPARE(a[0].temperature,-40.0);QCOMPARE(a[0].humidity,100.0);QCOMPARE(a[0].tick,quint32(0xfffffff0));r[10]=1;r[11]=99;r[12]=800; QCOMPARE(decodeSlots(r).size(),2); }
 void invalid() { QVERIFY_EXCEPTION_THROWN(decodeSlots(QVector<quint16>(79)),std::runtime_error); QVector<quint16> r(80);r[0]=1;r[3]=1001;QVERIFY_EXCEPTION_THROWN(decodeSlots(r),std::runtime_error); }
 void base() { QVector<quint16> r(40);QVERIFY(!decodeBase(r).valid);r[19]=1;r[20]=7;r[21]=quint16(qint16(-1));r[22]=0;r[24]=3; auto s=decodeBase(r);QVERIFY(s.valid);QCOMPARE(s.temperature,-0.1);QCOMPARE(s.sequence,quint32(3));QVERIFY(!s.hasTick); }
 void identity() { Sample s;s.valid=true;s.node=9;s.sequence=100;s.tick=20; SampleTracker t;QVERIFY(t.observe(s));QVERIFY(!t.observe(s));s.sequence=1;s.tick=21;QVERIFY(t.observe(s));s.tick=0xfffffff0;QVERIFY(t.observe(s));s.tick=2;QVERIFY(t.observe(s));t.newEpoch();QVERIFY(t.observe(s)); }
 void correlatedRestart(){GatewayClock c;c.update(100000,0);QVERIFY(!c.updateBoot(1));QVERIFY(c.update(100,20000));QVERIFY(!c.updateBoot(2));QVERIFY(!c.updateBoot(2));QVERIFY(c.updateBoot(3));}
 void clockWrapAndRestart() { GatewayClock c;QVERIFY(!c.update(0xfffffff0,0));QVERIFY(!c.update(20,36));QVERIFY(c.update(100,20000)); }
};
QTEST_GUILESS_MAIN(ProtocolTest)
#include "protocol_test.moc"


