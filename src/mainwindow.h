#pragma once
#include "reports/reportservice.h"
#include <QMainWindow>
#include <optional>

class MainWindow final : public QMainWindow {
public:
    // 数据服务由调用方持有，并且在窗口关闭前保持有效。
    explicit MainWindow(QWidget* parent = nullptr,
        AdScale::IRecordService* records = nullptr, bool demo = false);

private:
    std::optional<AdScale::ReportService> reports_;
};
