#include "plot.h"
void Plot::paintEvent(QPaintEvent*){
 QPainter p(this);p.fillRect(rect(),QColor("#101d30"));p.setRenderHint(QPainter::Antialiasing);QRectF area(52,35,width()-110,height()-75);p.setPen(QColor("#62788d"));p.drawRect(area);
 p.setPen(QColor("#b8cadd"));p.drawText(12,20,QString("节点 %1   温度 ℃（左轴，橙色） / 湿度 %RH（右轴，蓝色）%2").arg(node).arg(paused?"   显示已暂停，后台继续采集":""));
 for(int i=0;i<=4;++i){double y=area.top()+area.height()*i/4.;p.setPen(QColor("#26394c"));p.drawLine(QPointF(area.left(),y),QPointF(area.right(),y));p.setPen(QColor("#a9bed1"));p.drawText(QRectF(0,y-9,46,20),Qt::AlignRight,QString::number(80-i*30));p.drawText(QRectF(area.right()+5,y-9,48,20),QString::number(100-i*25));}
 qint64 right=end?end:QDateTime::currentMSecsSinceEpoch();qint64 left=right-qint64(window);
 for(int i=0;i<3;++i){qint64 t=left+(right-left)*i/2;p.drawText(QRectF(area.left()+area.width()*i/2-38,area.bottom()+8,90,20),QDateTime::fromMSecsSinceEpoch(t).toString("HH:mm:ss"));}
 p.save();p.setClipRect(area);auto v=points.value(node);
 for(int channel=0;channel<2;++channel){QPainterPath path;bool start=true;qint64 prev=0;
 for(const auto&a:v){if(a.ms<left){start=true;continue;}if(a.ms>right)break;double x=area.left()+(a.ms-left)/window*area.width();double y=channel?(100-a.h)/100.0:(80-a.t)/120.0;y=area.top()+y*area.height();if(start||a.gap||a.ms-prev>10000)path.moveTo(x,y);else path.lineTo(x,y);p.setPen(QPen(channel?QColor("#39bff9"):QColor("#ffb35c"),4));p.drawPoint(QPointF(x,y));start=false;prev=a.ms;}
 p.setPen(QPen(channel?QColor("#39bff9"):QColor("#ffb35c"),2));p.drawPath(path);}
 p.restore();if(v.isEmpty()){p.setPen(Qt::white);p.drawText(area,Qt::AlignCenter,"-- 暂无观察到的新样本 --");}
}


