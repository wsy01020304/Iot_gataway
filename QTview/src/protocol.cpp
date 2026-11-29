#include "protocol.h"
static void validate(Sample&s) {
 if(s.temperature < -40 || s.temperature > 80 || s.humidity>100) throw std::runtime_error("temperature/humidity outside firmware range");
}
QVector<Sample> decodeSlots(const QVector<quint16>&r) {
 if(r.size()!=80)throw std::runtime_error("expected 80 registers");
 QVector<Sample> out;
 for(int b=0;b<80;b+=10){if(r[b]==0)continue;if(r[b]!=1)throw std::runtime_error("invalid slot flag");Sample s;s.valid=true;s.node=r[b+1];s.temperature=qint16(r[b+2])/10.0;s.humidity=r[b+3]/10.0;s.sequence=join32(r[b+4],r[b+5]);s.tick=join32(r[b+6],r[b+7]);s.age=join32(r[b+8],r[b+9]);validate(s);out<<s;}
 return out;
}
Sample decodeBase(const QVector<quint16>&r) {
 if(r.size()!=40)throw std::runtime_error("expected 40 registers");
 Sample s;s.hasTick=false;
 if(r[19]==0)return s;
 if(r[19]!=1)throw std::runtime_error("invalid mirror flag");
 s.valid=true;s.node=r[20];s.temperature=qint16(r[21])/10.0;s.humidity=r[22]/10.0;s.sequence=join32(r[23],r[24]);validate(s);return s;
}

