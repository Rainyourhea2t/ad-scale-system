#pragma once
#include "shared/service_contract.h"
class QWidget;
QString editPatient(QWidget*,AdScale::IRecordService&,QString site,QString id={});
