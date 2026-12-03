#pragma once
#include <QWidget>
#include <QJsonObject>

class QComboBox;
class QSpinBox;

class AssessmentPage final : public QWidget {
public:
    explicit AssessmentPage(QWidget* parent = nullptr);
private:
    QJsonObject collectAnswers() const;   // 按固定题号收集答案，未答写 null

    QSpinBox* educationSpin = nullptr;    // A6 受教育程度（数值）
    QComboBox* maritalCombo = nullptr;    // A8 婚姻状况
    QComboBox* livingCombo = nullptr;     // A9.1 近一年和谁住
    QComboBox* siblingCombo = nullptr;    // A9.3 有无兄弟姐妹
    QComboBox* friendsCombo = nullptr;    // A9.4 朋友数量
    QComboBox* neighborCombo = nullptr;   // A9.5 与邻居关系
    QComboBox* sourceCombo = nullptr;     // A10 病例来源
};
