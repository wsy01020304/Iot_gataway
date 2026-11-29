#pragma once
#include <QtWidgets>
class AuthWorker:public QObject{
 Q_OBJECT
public slots:
 void execute(QString file,QString username,QString password,bool registration);
signals:
 void result(bool ok,bool registration,QString message);
};
class LoginDialog:public QDialog{
 Q_OBJECT
 QThread workerThread;AuthWorker *worker;QLineEdit *username,*password,*confirm;QTabWidget*tabs;QPushButton *submit;QLabel *message;QString file;
public:
 explicit LoginDialog(QString database,QWidget*parent=nullptr);~LoginDialog();QString account()const{return username->text().trimmed().toLower();}
signals:
 void request(QString file,QString username,QString password,bool registration);
};
