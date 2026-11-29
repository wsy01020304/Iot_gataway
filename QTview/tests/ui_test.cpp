#include <QtTest>
#include "mainwindow.h"
class UiTest:public QObject{
 Q_OBJECT
private slots:
 void simulationPauseKeepsAcquiring(){
  QTemporaryDir dir;MainWindow w(dir.path());w.show();w.runSimulation();auto table=w.findChild<QTableWidget*>();QVERIFY(table);QTRY_COMPARE(table->rowCount(),3);QVERIFY(table->item(0,1)->text().toDouble()<0);QCOMPARE(table->item(2,2)->text(),QString("100.0"));
  QString seq=table->item(0,3)->text();for(auto box:w.findChildren<QCheckBox*>())if(box->text()=="暂停绘图")box->setChecked(true);
  QTRY_VERIFY_WITH_TIMEOUT(table->item(0,3)->text()!=seq,3000);QVERIFY(QFile::exists(dir.path()+"/observed.sqlite"));
 }
 void duplicatePolling(){
  Acquisition a;QSignalSpy fresh(&a,&Acquisition::freshSample);QSignalSpy views(&a,&Acquisition::samples);SerialConfig c;c.simulation=true;c.interval=50;a.start(c);QTest::qWait(500);a.stop();QVERIFY(views.count()>=5);QCOMPARE(fresh.count(),3); // one two-second sample per node, despite ten polls
 }
};
int main(int argc,char**argv){QApplication app(argc,argv);QCoreApplication::setOrganizationName("GatewaySoftwareTests");QCoreApplication::setApplicationName("IsolatedSimulation");QFontDatabase::addApplicationFont("C:/Windows/Fonts/msyh.ttc");qRegisterMetaType<Sample>();qRegisterMetaType<QVector<Sample>>();qRegisterMetaType<DbConfig>();UiTest t;return QTest::qExec(&t,argc,argv);}
#include "ui_test.moc"
