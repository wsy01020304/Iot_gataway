#pragma once
#include "acquisition.h"
#include "storage.h"
#include "plot.h"
class MainWindow:public QMainWindow{
 Q_OBJECT
 Acquisition acquisition;QThread *worker=new QThread;Storage*storage=nullptr;QComboBox *ports,*baud,*nodeChoice,*driver;QSpinBox *slave,*interval,*timeout,*dbPort;
 QLineEdit *gateway,*host,*database,*user,*password;QCheckBox *autoReconnect,*simulation,*dbEnable,*approved,*allowSim,*saveSecret;
 QPushButton *connectButton;QLabel *rs,*lora,*mqtt,*latest,*counters,*dbState,*dbCounts,*lossLabel,*modeLabel;
 QPlainTextEdit *logs,*diagnostics;QTableWidget*table;Plot*plot;QMap<int,Sample> nodes;QMap<int,qint64> observed;QSet<QString> inFlight;quint64 ingressLost=0;bool active=false,healthy=false;QElapsedTimer monotonic;QTimer refresh;
 void log(QString);void refreshPorts();void toggle();void sample(Sample);void snapshots(QVector<Sample>);void updateView();void databaseConfig(bool);DbConfig config()const;void saveSettings();
public:
 explicit MainWindow(QString dataPath=QString(),QWidget*p=nullptr);~MainWindow();void useNetwork(QString file);void connectPort(QString port){int i=ports->findData(port);if(i>0&&port.compare("COM5",Qt::CaseInsensitive)!=0){ports->setCurrentIndex(i);simulation->setChecked(false);toggle();}}void runSimulation(){simulation->setChecked(true);toggle();}
};


