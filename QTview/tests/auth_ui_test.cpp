#include <QtTest>
#include "logindialog.h"
class AuthUiTest:public QObject{
 Q_OBJECT
private slots:
 void registerThenLogin(){QTemporaryDir dir;LoginDialog dialog(dir.path()+"/NetWork.sqlite");dialog.show();auto u=dialog.findChild<QLineEdit*>("authUsername");auto p=dialog.findChild<QLineEdit*>("authPassword");auto c=dialog.findChild<QLineEdit*>("authConfirm");auto b=dialog.findChild<QPushButton*>("authSubmit");auto tabs=dialog.findChild<QTabWidget*>();QVERIFY(u&&p&&c&&b&&tabs);tabs->setCurrentIndex(1);u->setText("test_operator");p->setText("TEST-ONLY-Password-123");c->setText("different");b->click();QVERIFY(b->isEnabled());QCOMPARE(tabs->currentIndex(),1);c->setText(p->text());b->click();QTRY_COMPARE_WITH_TIMEOUT(tabs->currentIndex(),0,10000);QVERIFY(p->text().isEmpty());p->setText("wrong");b->click();QTRY_VERIFY_WITH_TIMEOUT(b->isEnabled(),10000);QCOMPARE(dialog.result(),int(QDialog::Rejected));p->setText("TEST-ONLY-Password-123");b->click();QTRY_COMPARE_WITH_TIMEOUT(dialog.result(),int(QDialog::Accepted),10000);QCOMPARE(dialog.account(),QString("test_operator"));}
};
int main(int argc,char**argv){QApplication app(argc,argv);QFontDatabase::addApplicationFont("C:/Windows/Fonts/msyh.ttc");AuthUiTest t;return QTest::qExec(&t,argc,argv);}
#include "auth_ui_test.moc"
