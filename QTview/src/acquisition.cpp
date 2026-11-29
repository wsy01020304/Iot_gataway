#include "acquisition.h"
Acquisition::Acquisition(QObject*p):QObject(p) {
 elapsed.start();timer.setSingleShot(true);retry.setSingleShot(true);
 connect(&timer,&QTimer::timeout,this,&Acquisition::request);
 connect(&retry,&QTimer::timeout,this,&Acquisition::open);
}
void Acquisition::start(const SerialConfig&c) {stop();cfg=c;wanted=true;backoff=1;session=QUuid::createUuid().toString(QUuid::WithoutBraces);tracker.newEpoch();clock.clear();haveBoot=false;emit epoch(session);open();}
void Acquisition::stop(){wanted=false;++generation;timer.stop();retry.stop();if(client){client->disconnect(this);client->disconnectDevice();client->deleteLater();client=nullptr;}pending=nullptr;emit status("已断开 / 数据失效");}
void Acquisition::open(){
 if(!wanted)return;
 if(cfg.simulation){emit status("模拟数据 / 非实机");schedule(4);return;}
 ++generation;if(client){client->disconnect(this);client->deleteLater();}
 client=new RtuClient(this);mode=0;step=0;failures=0;
 client->setConnectionParameter(QModbusDevice::SerialPortNameParameter,cfg.port);
 client->setConnectionParameter(QModbusDevice::SerialBaudRateParameter,cfg.baud);
 client->setConnectionParameter(QModbusDevice::SerialDataBitsParameter,QSerialPort::Data8);
 client->setConnectionParameter(QModbusDevice::SerialParityParameter,QSerialPort::NoParity);
 client->setConnectionParameter(QModbusDevice::SerialStopBitsParameter,QSerialPort::OneStop);
 client->setTimeout(cfg.timeout);client->setNumberOfRetries(1);client->setInterFrameDelay(4000);
 connect(client,&QModbusDevice::stateChanged,this,[this](QModbusDevice::State s){if(!wanted)return;if(s==QModbusDevice::ConnectedState){emit status("串口已打开 / 等待首次应答");emit log("本地串口打开成功；尚未验证网关");step=0;schedule(4);}else if(s==QModbusDevice::UnconnectedState)lost("串口断开");});
 if(!client->connectDevice())lost("串口无法打开：可能被 XCOM 占用、无权限或设备不存在");
}
void Acquisition::lost(QString why){
 if(!wanted)return;
 timer.stop();emit status("通信中断 / 数据失效");emit log(why+"；检查USB与串口占用");
 if(cfg.reconnect&&!retry.isActive()){emit log(QString("%1秒后重连").arg(backoff));retry.start(backoff*1000);backoff=qMin(16,backoff*2);}
}
void Acquisition::schedule(int ms){if(wanted)timer.start(qMax(4,ms));}
void Acquisition::request(){
 if(!wanted||pending)return;
 if(cfg.simulation){simulate();schedule(cfg.interval);return;}
 if(!client||client->state()!=QModbusDevice::ConnectedState)return;
 int address=0,count=40;
 if(step==0){address=390;count=2;cycleTime.restart();}
 else if(step==1){cycleTime.restart();}
 else if(step==2){address=400;count=80;}
 else if(step==3){address=480;count=80;}
 else if(step==4){address=40;count=24;}
 else if(step==5){address=355;count=9;}
 else {address=322;count=1;}
 auto r=client->sendReadRequest(QModbusDataUnit(QModbusDataUnit::HoldingRegisters,address,count),cfg.slave);
 if(!r){lost("发送请求失败");return;}pending=r;int g=generation;
 auto done=[this,r,address,g](){if(g!=generation){r->deleteLater();return;}pending=nullptr;finish(r,address,g);r->deleteLater();};
 if(r->isFinished())done();else connect(r,&QModbusReply::finished,this,done);
}
void Acquisition::finish(QModbusReply*r,int address,int){
 if(!wanted)return;
 if(r->error()!=QModbusDevice::NoError){
  if(r->error()==QModbusDevice::ProtocolError){
   emit status("RS485 已应答 / 设备异常");backoff=1;failures=0;
   int ex=r->rawResult().exceptionCode();emit log(QString("地址%1 Modbus异常%2").arg(address).arg(ex));
   if(address==390&&ex==2){mode=1;emit log("扩展地址不存在：旧固件兼容模式，年龄为电脑估计");step=1;schedule(4);return;}
   if(step>=4){step=1;schedule(cfg.interval);return;}
   step=1;schedule(cfg.interval);return;
  }
  emit log("超时或帧错误："+r->errorString());emit status("RS485 查询失败 / 数据失效");
  if(++failures>=3){client->disconnectDevice();if(!retry.isActive())lost("连续3笔请求失败");return;}
  schedule(cfg.interval);return;
 }
 auto data=r->result();auto regs=data.values();int expected=address==390?2:(address==400||address==480?80:(address==0?40:(address==40?24:(address==355?9:1))));
 if(data.startAddress()!=address||regs.size()!=expected){emit log("应答长度/地址不匹配");emit status("协议错误 / 数据失效");schedule(cfg.interval);return;}
 backoff=1;failures=0;emit status("RS485 通信正常");emit registers(address,regs);
 try {
  if(address==390){if(regs[0]==0x0200&&regs[1]==16){mode=2;emit log("扩展协议0x0200 / 16槽");}else{mode=3;emit log(QString("未知扩展版本0x%1，槽位%2；只显示基础镜像").arg(regs[0],4,16,QChar('0')).arg(regs[1]));}step=1;}
  else if(address==0){emit baseStatus(regs);if(mode!=2){auto s=decodeBase(regs);if(s.valid)accept({s});}step=mode==2?2:4;}
  else if(address==400||address==480){accept(decodeSlots(regs));step=address==400?3:4;}
  else if(address==355){if(clock.updateBoot(regs[8])){session=QUuid::createUuid().toString(QUuid::WithoutBraces);tracker.newEpoch();clock.clear();emit epoch(session);emit log("网关启动计数变化：新采集分段");}step=6;}
  else if(address==40)step=5;else step=7;
 }catch(const std::exception&e){emit log("寄存器解析拒绝："+QString::fromUtf8(e.what()));emit status("数据格式异常");step=7;}
 if(step==4&&++cycle%25!=0)step=7;
 if(step==7){step=1;schedule(qMax(4,cfg.interval-int(cycleTime.elapsed())));}else schedule(4);
}
void Acquisition::accept(QVector<Sample> list){
 if(list.isEmpty())return;
 for(auto&s:list){if(s.hasTick&&clock.update(quint32(s.tick+s.age),elapsed.elapsed())){session=QUuid::createUuid().toString(QUuid::WithoutBraces);tracker.newEpoch();emit epoch(session);emit log("网关运行时间跳变：可能重启，建立新采集分段");}
  s.received=QDateTime::currentDateTimeUtc();s.session=session;s.simulated=cfg.simulation;
  if(tracker.observe(s)){s.id=QUuid::createUuid().toString(QUuid::WithoutBraces);emit freshSample(s);}
 }
 emit samples(list);
}
void Acquisition::simulate(){
 auto t=quint32(elapsed.elapsed());QVector<Sample> a;
 for(int i=0;i<3;++i){Sample s;s.valid=true;s.simulated=true;s.node=7+i*17;s.sequence=t/2000+1;s.tick=(t/2000)*2000;s.age=t-s.tick;s.temperature=-5+i*14+3*qSin(s.sequence*.1);s.humidity=i==0?0:(i==2?100:50+qSin(s.sequence*.15)*10);a<<s;}
 QVector<quint16>b(40);b[1]=1;b[2]=0;emit baseStatus(b);accept(a);
}


