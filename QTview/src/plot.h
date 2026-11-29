#pragma once
#include "protocol.h"
#include <QtWidgets>
class Plot : public QWidget {
 Q_OBJECT
 struct Point{qint64 ms;double t,h;bool gap;};QHash<int,QVector<Point>> points;QSet<int> gaps;int node=0;bool paused=false,follow=true,broken=true;qint64 end=0;double window=120000;
public:
 explicit Plot(QWidget*p=nullptr):QWidget(p){setMinimumHeight(220);}
 void add(const Sample&s){if(!points.contains(s.node)&&points.size()>=16){gaps.remove(points.begin().key());points.erase(points.begin());}auto&v=points[s.node];v<<Point{s.received.toMSecsSinceEpoch(),s.temperature,s.humidity,gaps.contains(s.node)};gaps.remove(s.node);if(v.size()>3600)v.remove(0,v.size()-3600);if(follow&&!paused)end=s.received.toMSecsSinceEpoch();if(!paused)update();}
 void setNode(int n){node=n;update();}void pause(bool p){paused=p;if(!p&&follow)end=QDateTime::currentMSecsSinceEpoch();update();}
 void setFollow(bool f){follow=f;if(f&&!paused){end=QDateTime::currentMSecsSinceEpoch();update();}}
 void clear(){points.clear();update();}void gap(bool b){if(b)for(auto n:points.keys())gaps.insert(n);}
 void zoom(double factor){window=qBound(10000.0,window*factor,86400000.0);update();}
protected:
 void wheelEvent(QWheelEvent*e)override{zoom(e->angleDelta().y()>0?.8:1.25);}
 void paintEvent(QPaintEvent*)override;
};

