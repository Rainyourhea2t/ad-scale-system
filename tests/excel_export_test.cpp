#include "demo/demorecordservice.h"
#include "reports/excelreport.h"
#include "reports/reportservice.h"

#include <QCoreApplication>
#include <QDebug>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QTemporaryDir>
#include <xlsxdocument.h>

namespace {

using namespace AdScale;

bool checkFilteredExport(ReportService& reports, const QTemporaryDir& directory)
{
    AssessmentFilter filter;
    filter.hospitalId = QStringLiteral("H002");
    filter.scaleCode = QStringLiteral("DEMO-01");
    const auto path = directory.filePath(QStringLiteral("筛选结果.xlsx"));
    const auto result = reports.exportExcel(filter, path);
    if (!result.ok() || result.data->assessmentCount != 1 || result.data->patientCount != 1
        || result.data->hospitalCount != 2) {
        return false;
    }

    QXlsx::Document workbook(path);
    if (!workbook.load()
        || workbook.sheetNames() != QStringList{QStringLiteral("查询明细"), QStringLiteral("统计汇总")}
        || !workbook.selectSheet(QStringLiteral("查询明细"))
        || workbook.read(2, 3).toString() != QStringLiteral("P001")
        || workbook.read(2, 6).toString() != QStringLiteral("演示医院一")
        || workbook.read(2, 8).toString() != QStringLiteral("演示医院二")
        || workbook.read(2, 13).toString() != QStringLiteral("已提交")
        || workbook.read(1, 14).toString() != QStringLiteral("DEMO-01 / 1.0 / A1")
        || !workbook.read(2, 14).isValid() || workbook.read(2, 14).toDouble() != 0.0
        || workbook.read(3, 1).isValid()) {
        return false;
    }
    if (!workbook.selectSheet(QStringLiteral("统计汇总")) || workbook.read(3, 2).toInt() != 1
        || workbook.read(4, 2).toInt() != 0 || workbook.read(5, 2).toInt() != 1
        || workbook.read(8, 1).toString() != filter.scaleCode || workbook.read(8, 2).toInt() != 1) {
        return false;
    }

    QFile jsonFile(directory.filePath(QStringLiteral("筛选结果.json")));
    if (!reports.exportData(filter, jsonFile.fileName()).ok() || !jsonFile.open(QIODevice::ReadOnly)) {
        return false;
    }
    const auto json = QJsonDocument::fromJson(jsonFile.readAll()).object();
    return json.value(QStringLiteral("schemaVersion")).toInt() == 1
        && json.value(QStringLiteral("hospitals")).toArray().size() == 2
        && json.value(QStringLiteral("patients")).toArray().size() == 1
        && json.value(QStringLiteral("assessments")).toArray().size() == 1;
}

bool checkAnswerTypes(const QTemporaryDir& directory)
{
    const Hospital hospital{QStringLiteral("H001"), QStringLiteral("演示医院")};
    Patient patient;
    patient.patientId = QStringLiteral("patient-1");
    patient.hospitalId = hospital.hospitalId;
    patient.localPatientNo = QStringLiteral("001");
    Assessment record;
    record.assessmentId = QStringLiteral("assessment-1");
    record.patientId = patient.patientId;
    record.hospitalId = hospital.hospitalId;
    record.scaleCode = QStringLiteral("DEMO-01");
    record.scaleVersion = QStringLiteral("1.0");
    record.answers = {
        {QStringLiteral("A1"), 0.5},
        {QStringLiteral("A2"), QStringLiteral("NA")},
        {QStringLiteral("A3"), QJsonValue()},
        {QStringLiteral("A4"), QStringLiteral("=1+1")}
    };
    const auto path = directory.filePath(QStringLiteral("types.xlsx"));
    if (!writeExcelReport(path, {record}, {patient}, {hospital}, {}).ok()) {
        return false;
    }
    QXlsx::Document workbook(path);
    return workbook.load() && workbook.selectSheet(QStringLiteral("查询明细"))
        && workbook.read(2, 3).toString() == patient.localPatientNo
        && workbook.read(2, 14).toDouble() == 0.5
        && workbook.read(2, 15).toString() == QStringLiteral("NA")
        && !workbook.read(2, 16).isValid()
        && workbook.read(2, 17).toString() == QStringLiteral("=1+1");
}

bool checkEmptyExport(ReportService& reports, const QTemporaryDir& directory)
{
    AssessmentFilter filter;
    filter.hospitalId = QStringLiteral("unmatched");
    const auto path = directory.filePath(QStringLiteral("empty.xlsx"));
    const auto result = reports.exportExcel(filter, path);
    if (!result.ok() || result.data->assessmentCount != 0) {
        return false;
    }
    QXlsx::Document workbook(path);
    return workbook.load() && workbook.selectSheet(QStringLiteral("查询明细"))
        && workbook.read(1, 1).isValid() && !workbook.read(2, 1).isValid()
        && workbook.selectSheet(QStringLiteral("统计汇总")) && workbook.read(3, 2).isValid()
        && workbook.read(3, 2).toInt() == 0;
}

} // namespace

int main(int argc, char* argv[])
{
    QCoreApplication app(argc, argv);
    const QTemporaryDir directory;
    if (!directory.isValid()) {
        qCritical() << "Cannot create export test directory";
        return 1;
    }
    AdScale::DemoRecordService records;
    AdScale::ReportService reports(records);
    if (!checkFilteredExport(reports, directory)) {
        qCritical() << "Filtered Excel/JSON export did not match the demo data";
        return 1;
    }
    if (!checkAnswerTypes(directory)) {
        qCritical() << "Excel export did not preserve answer types";
        return 1;
    }
    if (!checkEmptyExport(reports, directory)) {
        qCritical() << "Empty export did not contain headers and zero totals";
        return 1;
    }
    if (reports.exportExcel({}, directory.filePath(QStringLiteral("missing/report.xlsx"))).code
        != AdScale::ErrorCode::FileError) {
        qCritical() << "Excel export did not report an invalid destination";
        return 1;
    }
    return 0;
}
