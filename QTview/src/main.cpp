#include "mainwindow.h"
#include "logindialog.h"
#include <QtSerialPort/QSerialPortInfo>
int main(int argc,char**argv){
 QApplication app(argc,argv);QCoreApplication::setOrganizationName("GatewayTools");QCoreApplication::setApplicationName("QTGateway");
 if(app.platformName()=="offscreen"){QFontDatabase::addApplicationFont("C:/Windows/Fonts/msyh.ttc");QFontDatabase::addApplicationFont("C:/Windows/Fonts/arial.ttf");app.setFont(QFont("Microsoft YaHei",9));}
 qRegisterMetaType<Sample>();qRegisterMetaType<QVector<Sample>>();qRegisterMetaType<DbConfig>();
 const auto args=app.arguments();int pf=args.indexOf("--ports-file");if(pf>=0&&pf+1<args.size()){QFile f(args[pf+1]);f.open(QIODevice::WriteOnly);for(const auto&p:QSerialPortInfo::availablePorts())f.write((p.portName()+" | "+p.description()+" | "+p.manufacturer()+"\n").toUtf8());return 0;}if(args.contains("--list-ports")){for(const auto&p:QSerialPortInfo::availablePorts())qInfo().noquote()<<p.portName()<<p.description()<<p.manufacturer();return 0;}
 int probe=args.indexOf("--probe-port");if(probe>=0&&probe+1<args.size()){
 QString port=args[probe+1];if(port.compare("COM5",Qt::CaseInsensitive)==0)return 3;
 int pl=args.indexOf("--probe-log");QString logFile=pl>=0&&pl+1<args.size()?args[pl+1]:"docs/hardware-probe.txt";QFile out(logFile);if(!out.open(QIODevice::WriteOnly))return 4;
 Acquisition ac;QObject::connect(&ac,&Acquisition::log,&app,[&](QString s){out.write((QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs)+" "+s+"\n").toUtf8());out.flush();});
 QObject::connect(&ac,&Acquisition::status,&app,[&](QString s){out.write(("状态 "+s+"\n").toUtf8());out.flush();});
 QObject::connect(&ac,&Acquisition::registers,&app,[&](int a,QVector<quint16>r){QStringList v;for(auto x:r)v<<QString::number(x);out.write((QString("真实应答 地址%1 ").arg(a)+v.join(',')+"\n").toUtf8());out.flush();});
 SerialConfig c;c.port=port;c.reconnect=false;ac.start(c);QTimer::singleShot(8000,&app,&QCoreApplication::quit);int result=app.exec();ac.stop();return result;
 }
 QSettings settings;QSettings networkConfig(QCoreApplication::applicationDirPath()+"/network.ini",QSettings::IniFormat);
 QString networkFile=networkConfig.value("database/file",settings.value("networkDatabase",QCoreApplication::applicationDirPath()+"/NetWork.sqlite")).toString();int nd=args.indexOf("--network-db");if(nd>=0&&nd+1<args.size())networkFile=args[nd+1];networkFile=QFileInfo(networkFile).absoluteFilePath();
 LoginDialog login(networkFile);
 if(args.contains("--login-preview")){int shot=args.indexOf("--screenshot");if(shot>=0&&shot+1<args.size()){auto filename=args[shot+1];QTimer::singleShot(1200,&login,[&login,filename]{login.grab().save(filename);});}QTimer::singleShot(2000,&login,&QDialog::reject);}
 if(login.exec()!=QDialog::Accepted)return 0;
 settings.setValue("networkDatabase",networkFile);
 QString dataPath;int i=args.indexOf("--data-dir");if(i>=0&&i+1<args.size())dataPath=args[i+1];MainWindow w(dataPath);w.useNetwork(networkFile);w.setWindowTitle(w.windowTitle()+" · 当前用户："+login.account());w.show();
 if(args.contains("--simulate"))w.runSimulation();
 int cp=args.indexOf("--connect-port");if(cp>=0&&cp+1<args.size())w.connectPort(args[cp+1]);
 i=args.indexOf("--screenshot");if(i>=0&&i+1<args.size()){QString f=args[i+1];QTimer::singleShot(2500,&w,[&w,f]{w.grab().save(f);});}
 if(args.contains("--smoke-test"))QTimer::singleShot(3500,&app,&QCoreApplication::quit);
 return app.exec();
}






