#pragma once
#include <QtCore>
#include <QtSql>
class AuthStore {
 QString file;
public:
 explicit AuthStore(QString path):file(path){}
 QString initialize();QString registerUser(QString username,const QString&password);bool login(QString username,const QString&password);
};
