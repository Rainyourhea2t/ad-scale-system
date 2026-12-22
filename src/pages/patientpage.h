#pragma once
#include <QWidget>
#include "shared/service_contract.h"

class QLineEdit;
class QRadioButton;
class QDateEdit;
class QComboBox;

//患者资料页面；数据操作通过 shared/service_contract.h 对接数据管理。
class PatientPage final : public QWidget {
public:
    explicit PatientPage(QWidget* parent = nullptr, AdScale::IRecordService *service = nullptr);
private:
    QLineEdit* nameEdit = nullptr;        // 姓名输入框
    QLineEdit* noEdit = nullptr;          // localPatientNo，本院患者编号（可空）
    QRadioButton* maleRadio = nullptr;    // 性别：男
    QRadioButton* femaleRadio = nullptr;  // 性别：女
    QDateEdit* birthEdit = nullptr;       // 出生日期
    QComboBox* hospitalCombo = nullptr;   // 登记医院下拉框
};