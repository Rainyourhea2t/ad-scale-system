#pragma once
#include <QWidget>
#include <QJsonObject>
#include <QVector>
#include <QPair>
#include "shared/service_contract.h"

class QFormLayout;

struct QuestionDef {
    QString no;                                  // 题号，如 A6
    QString text;                                // 题目文字
    QString type;                                // 数字 / 单选 / 文本 / 日期
    QVector<QPair<QString, QString>> options;    // 显示文字, 编码
    bool required = false;
    double min = 0.0;
    double max = 0.0;
    int decimals = 0;                            // 小数位，0=整数
};

class AssessmentPage final : public QWidget {
public:
    explicit AssessmentPage(QWidget* parent = nullptr,
        AdScale::IRecordService* service = nullptr);
private:
    QJsonObject collectAnswers() const;
    bool saveCurrentAssessment(AdScale::SaveMode mode);

    QVector<QuestionDef> defs_;
    QVector<QWidget*> widgets_;
    AdScale::IRecordService* service_ = nullptr;
    QString currentAssessmentId_;   // 已保存记录编号：首次为空，保存后回填，下次带回更新
};