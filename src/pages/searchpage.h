#pragma once
#include <QWidget>

// C 负责查询界面；统计和导出通过 IReportService 对接。
class SearchPage final : public QWidget {
public:
    explicit SearchPage(QWidget* parent = nullptr);
};
