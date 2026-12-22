#include "historywidget.h"
#include <QPainter>
#include <QPaintEvent>
#include <QPainterPath>
#include <algorithm>
HistoryWidget::HistoryWidget(QWidget *parent): QWidget(parent) { setMinimumHeight(180); }
void HistoryWidget::setValues(const QVector<QPair<QDateTime,double>> &v) { points=v; update(); }
void HistoryWidget::paintEvent(QPaintEvent *) {
    QPainter p(this); p.setRenderHint(QPainter::Antialiasing);
    p.fillRect(rect(), QColor("#ffffff"));
    QRect area = rect().adjusted(48,18,-18,-30);
    p.setPen(QColor("#d9e1ea"));
    for(int i=0;i<5;i++){ int y=area.top()+i*area.height()/4; p.drawLine(area.left(),y,area.right(),y); }
    p.setPen(QColor("#526174")); p.drawText(8,area.top()+8,"温度");
    if(points.size()<2){ p.drawText(area,Qt::AlignCenter,"收到设备数据后显示温度趋势"); return; }
    double lo=points.first().second, hi=lo;
    for(const auto &v:points){lo=std::min(lo,v.second);hi=std::max(hi,v.second);}
    if(hi-lo<0.5){hi+=0.5;lo-=0.5;}
    QPainterPath path;
    for(int i=0;i<points.size();++i){
        double x=area.left()+double(i)/(points.size()-1)*area.width();
        double y=area.bottom()-(points[i].second-lo)/(hi-lo)*area.height();
        if(i==0) path.moveTo(x,y); else path.lineTo(x,y);
    }
    p.setPen(QPen(QColor("#2476d2"),2.5)); p.drawPath(path);
    p.setPen(QColor("#526174"));
    p.drawText(area.left(),height()-7,points.first().first.toString("HH:mm"));
    p.drawText(area.right()-50,height()-7,points.last().first.toString("HH:mm"));
}
