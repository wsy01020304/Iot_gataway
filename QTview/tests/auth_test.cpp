#include <QtTest>
#include "authstore.h"
class AuthTest:public QObject{
 Q_OBJECT
private slots:
 void accounts(){QTemporaryDir d;QString file=d.path()+"/NetWork.sqlite";AuthStore a(file);QString pass="TEST-Only-Strong-Password-42";QVERIFY(a.initialize().isEmpty());QVERIFY(a.registerUser("Test_User",pass).isEmpty());QVERIFY(!a.registerUser("test_user",pass).isEmpty());QVERIFY(!a.registerUser("x';DROP TABLE gateway_users;--",pass).isEmpty());QVERIFY(!a.registerUser("shortpass","123").isEmpty());QVERIFY(a.login("TEST_USER",pass));QVERIFY(!a.login("TEST_USER","wrong"));AuthStore after(file);QVERIFY(after.initialize().isEmpty());QVERIFY(after.login("test_user",pass));QVERIFY(after.registerUser("another_user",pass).isEmpty());auto db=QSqlDatabase::addDatabase("QSQLITE","inspect-auth");db.setDatabaseName(file);QVERIFY(db.open());{QSqlQuery q(db);QVERIFY(q.exec("SELECT password_hash,salt,iterations FROM gateway_users ORDER BY id"));QVERIFY(q.next());auto h=q.value(0).toByteArray();auto salt=q.value(1).toByteArray();QCOMPARE(h.size(),32);QVERIFY(h!=pass.toUtf8());QCOMPARE(salt.size(),16);QCOMPARE(q.value(2).toInt(),600000);QVERIFY(q.next());QVERIFY(q.value(0).toByteArray()!=h);QVERIFY(q.value(1).toByteArray()!=salt);}db.close();db=QSqlDatabase();QSqlDatabase::removeDatabase("inspect-auth");}
 void lockedAndUnavailable(){QTemporaryDir d;AuthStore a(d.path()+"/users.sqlite");QVERIFY(a.initialize().isEmpty());QVERIFY(a.registerUser("locked_user","TEST-Strong-Pass-Only").isEmpty());for(int i=0;i<5;++i)QVERIFY(!a.login("locked_user","wrong"));QVERIFY(!a.login("locked_user","TEST-Strong-Pass-Only"));AuthStore b(d.path()+"/missing/none.sqlite");QVERIFY(!b.initialize().isEmpty());QVERIFY(!b.login("anyone","anything"));}
};
QTEST_GUILESS_MAIN(AuthTest)
#include "auth_test.moc"
