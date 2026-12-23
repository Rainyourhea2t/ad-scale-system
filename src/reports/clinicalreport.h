#pragma once
#include "storage/workflow.h"
#include <QWidget>
namespace Clinical {
using AdScale::History;
QString summary(const History&);
QString value(const History&,QString field);
QList<QPair<QString,QString>> dimensions(const History&);
bool comparable(const History&,const History&);
QString document(const QList<History>&,int type);
void output(QWidget*,QString html,bool pdf);
bool pdfFile(QString html,QString path);
class Chart final:public QWidget{
public:
    QList<History> data;
    QString field;
    Chart(){setMinimumHeight(210);}
    void paintEvent(QPaintEvent*) override;
};
}
