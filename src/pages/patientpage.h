#pragma once
#include <QWidget>

// A 负责患者资料页面；数据操作通过 shared/service_contract.h 对接 B。
class PatientPage final : public QWidget {
public:
    explicit PatientPage(QWidget* parent = nullptr);
};
