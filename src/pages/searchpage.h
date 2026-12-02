#pragma once
#include "shared/service_contract.h"
#include <QWidget>

class QCheckBox;
class QComboBox;
class QDateEdit;
class QLabel;
class QPushButton;
class QTableWidget;

class SearchPage final : public QWidget {
public:
    explicit SearchPage(QWidget* parent = nullptr,
        AdScale::IRecordService* records = nullptr,
        AdScale::IReportService* reports = nullptr, bool demo = false);

    bool refresh();

private:
    bool search();
    void filtersChanged();
    void clearResults();
    void showResults(const QList<AdScale::Assessment>& records,
        const AdScale::Statistics& statistics);
    void showDetails();
    void importData();
    void exportData();
    void showMessage(const QString& message);

    AdScale::IRecordService* records_;
    AdScale::IReportService* reports_;
    QMap<QString, QString> patientNames_;
    QMap<QString, QString> hospitalNames_;
    std::optional<AdScale::AssessmentFilter> appliedFilter_;
    QComboBox* patient_;
    QComboBox* hospital_;
    QComboBox* scale_;
    QComboBox* state_;
    QCheckBox* useFrom_;
    QCheckBox* useTo_;
    QDateEdit* dateFrom_;
    QDateEdit* dateTo_;
    QPushButton* searchButton_;
    QPushButton* importButton_;
    QPushButton* exportButton_;
    QPushButton* detailButton_;
    QLabel* statistics_;
    QLabel* scaleCounts_;
    QLabel* message_;
    QTableWidget* table_;
};
