#include "authstore.h"
#include <QtNetwork/qpassworddigestor.h>
namespace {
const int Work=600000;
struct Connection {
 QString name=QUuid::createUuid().toString();QSqlDatabase db;
 explicit Connection(const QString&file){db=QSqlDatabase::addDatabase("QSQLITE",name);db.setDatabaseName(file);db.setConnectOptions("QSQLITE_BUSY_TIMEOUT=3000");db.open();}
 ~Connection(){db.close();db=QSqlDatabase();QSqlDatabase::removeDatabase(name);}
};
QString canonical(QString u){return u.trimmed().toLower();}
QByteArray key(const QString&p,const QByteArray&s,int work){return QPasswordDigestor::deriveKeyPbkdf2(QCryptographicHash::Sha256,p.toUtf8(),s,work,32);}
QByteArray salt(){QByteArray bytes(16,0);for(int i=0;i<16;i+=4){quint32 v=QRandomGenerator::system()->generate();memcpy(bytes.data()+i,&v,4);}return bytes;}
bool equal(const QByteArray&a,const QByteArray&b){if(a.size()!=b.size())return false;unsigned char diff=0;for(int i=0;i<a.size();++i)diff|=static_cast<unsigned char>(a[i])^static_cast<unsigned char>(b[i]);return diff==0;}
}
QString AuthStore::initialize(){
 Connection c(file);if(!c.db.isOpen())return "无法打开 NetWork 数据库，请检查路径、文件权限或 Navicat 创建结果";
 QSqlQuery q(c.db);if(!q.exec("CREATE TABLE IF NOT EXISTS gateway_users(id INTEGER PRIMARY KEY AUTOINCREMENT,username TEXT NOT NULL UNIQUE,password_hash BLOB NOT NULL,salt BLOB NOT NULL,algorithm TEXT NOT NULL DEFAULT 'PBKDF2-SHA256',iterations INTEGER NOT NULL,created_utc TEXT NOT NULL,last_login_utc TEXT,failed_attempts INTEGER NOT NULL DEFAULT 0,locked_until_ms INTEGER NOT NULL DEFAULT 0)"))return "账号表不可用，请检查数据库结构和写入权限";
 return {};
}
QString AuthStore::registerUser(QString username,const QString&password){
 username=canonical(username);if(!QRegularExpression("^[a-z0-9_]{3,32}$").match(username).hasMatch())return "账号需为3–32位英文字母、数字或下划线";
 if(password.size()<12||password.size()>128)return "密码长度须为12–128个字符";
 auto s=salt();auto h=key(password,s,Work);if(h.size()!=32)return "密码处理失败";
 Connection c(file);if(!c.db.isOpen())return "数据库不可用，未创建账号";
 QSqlQuery q(c.db);q.prepare("INSERT INTO gateway_users(username,password_hash,salt,iterations,created_utc) VALUES(?,?,?,?,?)");q.addBindValue(username);q.addBindValue(h);q.addBindValue(s);q.addBindValue(Work);q.addBindValue(QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs));
 if(!q.exec())return "账号已存在，或数据库写入失败";
 return {};
}
bool AuthStore::login(QString username,const QString&password){
 username=canonical(username);if(password.size()>128||username.size()>32)return false;
 Connection c(file);if(!c.db.isOpen())return false;
 QSqlQuery q(c.db);q.prepare("SELECT id,password_hash,salt,iterations,failed_attempts,locked_until_ms,algorithm FROM gateway_users WHERE username=?");q.addBindValue(username);if(!q.exec())return false;
 bool exists=q.next();qint64 id=exists?q.value(0).toLongLong():0;QByteArray expected=exists?q.value(1).toByteArray():QByteArray(32,'x');auto s=exists?q.value(2).toByteArray():QByteArray(16,'x');int work=exists?q.value(3).toInt():Work;int failures=exists?q.value(4).toInt():0;qint64 until=exists?q.value(5).toLongLong():0;QString algorithm=exists?q.value(6).toString():"PBKDF2-SHA256";q.finish();
 if(work<Work||work>2000000||s.size()!=16||expected.size()!=32||algorithm!="PBKDF2-SHA256")return false;
 bool ok=equal(key(password,s,work),expected);qint64 now=QDateTime::currentMSecsSinceEpoch();if(!exists||until>now)return false;
 if(!c.db.transaction())return false;
 QSqlQuery change(c.db);
 if(ok){change.prepare("UPDATE gateway_users SET failed_attempts=0,locked_until_ms=0,last_login_utc=? WHERE id=?");change.addBindValue(QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs));change.addBindValue(id);}
 else{change.prepare("UPDATE gateway_users SET failed_attempts=failed_attempts+1,locked_until_ms=CASE WHEN failed_attempts+1>=5 THEN ? ELSE 0 END WHERE id=?");change.addBindValue(now+30000);change.addBindValue(id);}
 Q_UNUSED(failures)
 if(!change.exec()||!c.db.commit()){c.db.rollback();return false;}return ok;
}

