#pragma once
#include "storage/workflow.h"
class QWidget;
namespace Research {
using namespace AdScale;
void seed(IRecordService &);
bool authenticate(bool clinic,bool trial=false);
bool isDemoSession();
bool confirmOperator(const QString &password);
QWidget *page(int index);
void testAccess(IRecordService &);
}
