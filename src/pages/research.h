#pragma once
#include "storage/workflow.h"
class QWidget;
namespace Research {
using namespace AdScale;
void seed(IRecordService &);
bool authenticate(bool clinic,bool trial=false);
bool isDemoSession();
void signOut();
bool confirmOperator(const QString &password);
struct Filters {
    QStringList sites,codes;
    QDate start,end;
    QString sex;
    int low=0,high=120;
};
QWidget *page(int index,Filters &studyScope);
void testAccess(IRecordService &);
}
