#include "excelreport.h"

#include <QBuffer>
#include <QColor>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>
#include <QStringList>
#include <array>
#include <tuple>
#include <utility>
#include <xlsxdocument.h>
#include <xlsxformat.h>
#include <xlsxworksheet.h>

namespace AdScale {
namespace {

constexpr int maxRows = 1'048'576;
constexpr int maxColumns = 16'384;
constexpr int maxCellTextLength = 32'767;
// A question ID is unique only within one scale and version.
using Question = std::tuple<QString, QString, QString>;

bool writeText(QXlsx::Worksheet& sheet, int row, int column, const QString& text,
    const QXlsx::Format& format = {})
{
    return text.size() <= maxCellTextLength && sheet.writeString(row, column, text, format);
}

bool writeTextRow(QXlsx::Worksheet& sheet, int row, const QStringList& values,
    const QXlsx::Format& format = {})
{
    for (int column = 0; column < values.size(); ++column) {
        if (!writeText(sheet, row, column + 1, values.at(column), format)) {
            return false;
        }
    }
    return true;
}

bool writeAnswer(QXlsx::Worksheet& sheet, int row, int column, const QJsonValue& value)
{
    switch (value.type()) {
    case QJsonValue::Null:
    case QJsonValue::Undefined:
        return true;
    case QJsonValue::Double:
        return sheet.writeNumeric(row, column, value.toDouble());
    case QJsonValue::Bool:
        return sheet.writeBool(row, column, value.toBool());
    case QJsonValue::String:
        return writeText(sheet, row, column, value.toString());
    case QJsonValue::Array:
        return writeText(sheet, row, column,
            QString::fromUtf8(QJsonDocument(value.toArray()).toJson(QJsonDocument::Compact)));
    case QJsonValue::Object:
        return writeText(sheet, row, column,
            QString::fromUtf8(QJsonDocument(value.toObject()).toJson(QJsonDocument::Compact)));
    }
    return false;
}

bool writeDetails(QXlsx::Worksheet& sheet, const QList<Assessment>& assessments,
    const QList<Patient>& patients, const QList<Hospital>& hospitals,
    const QXlsx::Format& headerFormat)
{
    const QStringList headers{
        QStringLiteral("记录编号"), QStringLiteral("患者编号"), QStringLiteral("病历号"),
        QStringLiteral("患者姓名"), QStringLiteral("登记医院编号"), QStringLiteral("登记医院"),
        QStringLiteral("评估医院编号"), QStringLiteral("评估医院"), QStringLiteral("量表编号"),
        QStringLiteral("量表版本"), QStringLiteral("评估日期"), QStringLiteral("录入时间（UTC）"),
        QStringLiteral("状态")
    };
    if (assessments.size() > maxRows - 1) {
        return false;
    }

    QMap<Question, int> questionColumns;
    for (const auto& record : assessments) {
        for (auto answer = record.answers.cbegin(); answer != record.answers.cend(); ++answer) {
            questionColumns.insert({record.scaleCode, record.scaleVersion, answer.key()}, 0);
        }
        if (questionColumns.size() > maxColumns - headers.size()) {
            return false;
        }
    }
    if (!writeTextRow(sheet, 1, headers, headerFormat)) {
        return false;
    }

    int column = headers.size() + 1;
    for (auto it = questionColumns.begin(); it != questionColumns.end(); ++it, ++column) {
        const auto& [scale, version, question] = it.key();
        const QString label = QStringLiteral("%1 / %2 / %3").arg(scale, version, question);
        if (!writeText(sheet, 1, column, label, headerFormat)) {
            return false;
        }
        it.value() = column;
    }
    sheet.setColumnWidth(1, 2, 39);
    sheet.setColumnWidth(3, headers.size(), 18);
    sheet.setColumnWidth(12, 12, 29);
    if (!questionColumns.isEmpty()) {
        sheet.setColumnWidth(headers.size() + 1, column - 1, 26);
    }

    QHash<QString, const Patient*> patientsById;
    for (const auto& patient : patients) {
        patientsById.insert(patient.patientId, &patient);
    }
    QHash<QString, QString> hospitalNames;
    for (const auto& hospital : hospitals) {
        hospitalNames.insert(hospital.hospitalId, hospital.name);
    }

    int row = 2;
    for (const auto& record : assessments) {
        const auto* patient = patientsById.value(record.patientId);
        if (!patient) {
            return false;
        }
        const QStringList values{
            record.assessmentId, record.patientId, patient->localPatientNo, patient->name,
            patient->hospitalId, hospitalNames.value(patient->hospitalId),
            record.hospitalId, hospitalNames.value(record.hospitalId),
            record.scaleCode, record.scaleVersion, record.assessmentDate.toString(Qt::ISODate),
            record.createdAt.toUTC().toString(Qt::ISODateWithMs),
            record.status == AssessmentStatus::Draft ? QStringLiteral("草稿") : QStringLiteral("已提交")
        };
        if (!writeTextRow(sheet, row, values)) {
            return false;
        }
        for (auto answer = record.answers.cbegin(); answer != record.answers.cend(); ++answer) {
            const int answerColumn = questionColumns.value(
                {record.scaleCode, record.scaleVersion, answer.key()});
            if (!writeAnswer(sheet, row, answerColumn, answer.value())) {
                return false;
            }
        }
        ++row;
    }
    return true;
}

bool writeStatistics(QXlsx::Worksheet& sheet, const Statistics& stats,
    const QXlsx::Format& headerFormat)
{
    sheet.setColumnWidth(1, 1, 24);
    sheet.setColumnWidth(2, 2, 14);
    if (!writeTextRow(sheet, 1, {QStringLiteral("统计项"), QStringLiteral("数量")}, headerFormat)) {
        return false;
    }
    const std::array<std::pair<QString, int>, 4> totals{{
        {QStringLiteral("患者数"), stats.patientCount},
        {QStringLiteral("记录数"), stats.assessmentCount},
        {QStringLiteral("草稿数"), stats.draftCount},
        {QStringLiteral("已提交数"), stats.submittedCount}
    }};
    int row = 2;
    for (const auto& [label, count] : totals) {
        if (!writeText(sheet, row, 1, label) || !sheet.writeNumeric(row, 2, count)) {
            return false;
        }
        ++row;
    }

    ++row;
    if (!writeTextRow(sheet, row, {QStringLiteral("量表编号"), QStringLiteral("记录数")}, headerFormat)) {
        return false;
    }
    for (auto it = stats.countByScale.cbegin(); it != stats.countByScale.cend(); ++it) {
        ++row;
        if (!writeText(sheet, row, 1, it.key()) || !sheet.writeNumeric(row, 2, it.value())) {
            return false;
        }
    }
    return true;
}

} // namespace

Result<TransferSummary> writeExcelReport(const QString& filePath,
    const QList<Assessment>& assessments, const QList<Patient>& patients,
    const QList<Hospital>& hospitals, const Statistics& statistics)
{
    QXlsx::Document workbook;
    const auto detailsName = QStringLiteral("查询明细");
    const auto summaryName = QStringLiteral("统计汇总");
    if (!workbook.addSheet(detailsName) || !workbook.addSheet(summaryName)) {
        return {ErrorCode::FileError, QStringLiteral("无法创建 Excel 工作表。"), {}, {}};
    }
    auto* details = static_cast<QXlsx::Worksheet*>(workbook.sheet(detailsName));
    auto* summary = static_cast<QXlsx::Worksheet*>(workbook.sheet(summaryName));
    QXlsx::Format headerFormat;
    headerFormat.setFontBold(true);
    headerFormat.setPatternForegroundColor(QColor(220, 232, 247));

    if (!writeDetails(*details, assessments, patients, hospitals, headerFormat)
        || !writeStatistics(*summary, statistics, headerFormat)) {
        return {ErrorCode::FileError,
            QStringLiteral("无法生成 Excel 工作表，请检查数据是否超过 Excel 的行、列或文字长度限制。"), {}, {}};
    }
    workbook.selectSheet(detailsName);

    // QXlsx closes the device after saving. Serialize before opening the replacement file.
    QByteArray contents;
    QBuffer buffer(&contents);
    if (!buffer.open(QIODevice::WriteOnly) || !workbook.saveAs(&buffer)) {
        return {ErrorCode::FileError, QStringLiteral("无法生成 Excel 文件。"), {}, {}};
    }
    QSaveFile file(filePath);
    if (!file.open(QIODevice::WriteOnly) || file.write(contents) != contents.size()
        || !file.commit()) {
        return {ErrorCode::FileError,
            QStringLiteral("无法保存 Excel 文件（%1）。").arg(file.errorString()), {}, {}};
    }
    const TransferSummary result{static_cast<int>(hospitals.size()),
        static_cast<int>(patients.size()), static_cast<int>(assessments.size()), 0};
    return {ErrorCode::Ok, {}, {}, result};
}

} // namespace AdScale
