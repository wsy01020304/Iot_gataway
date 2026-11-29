#pragma once
#include <QtCore>
#include <stdexcept>
struct Sample {
 bool valid=false,hasTick=true,simulated=false; int node=0;
 double temperature=0,humidity=0; quint32 sequence=0,tick=0,age=0;
 QString id,session,gateway; QDateTime received;
};
Q_DECLARE_METATYPE(Sample)
inline quint32 join32(quint16 hi,quint16 lo) { return (quint32(hi)<<16)|lo; }
QVector<Sample> decodeSlots(const QVector<quint16>&);
Sample decodeBase(const QVector<quint16>&);
class SampleTracker {
 QHash<int,QString> last;
public:
 bool observe(const Sample&s) { auto k=QString("%1/%2").arg(s.sequence).arg(s.hasTick?QString::number(s.tick):"legacy");if(last.value(s.node)==k)return false;last[s.node]=k;return true; }
 void newEpoch(){last.clear();}
};
class GatewayClock {
 bool known=false,haveBoot=false;quint16 boot=0;quint32 uptime=0; qint64 local=0;
public:
 bool update(quint32 now,qint64 ms) { bool reset=known && qAbs(qint64(quint32(now-uptime))-(ms-local))>5000;if(reset)haveBoot=false;known=true;uptime=now;local=ms;return reset; }
 bool updateBoot(quint16 value){bool reset=haveBoot&&boot!=value;haveBoot=true;boot=value;return reset;}
 void clear(){known=false;haveBoot=false;}
};


