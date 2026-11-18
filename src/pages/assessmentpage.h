#pragma once
#include <QWidget>

// A 负责量表页面及输入提示；B 负责最终校验和保存。
class AssessmentPage final : public QWidget {
public:
    explicit AssessmentPage(QWidget* parent = nullptr);
};
