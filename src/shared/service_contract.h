#pragma once

// 数据与调用标准 v1.0；Qt 6 + C++17。
// 仅声明公共数据与调用约定，不包含数据库、校验或页面实现。
#include <QDate>
#include <QDateTime>
#include <QJsonObject>
#include <QList>
#include <QMap>
#include <QString>
#include <optional>

namespace AdScale {

enum class ErrorCode {
    Ok, ValidationError, NotFound, Conflict,
    StorageError, FileError, UnsupportedVersion
};

struct FieldError {
    QString field;
    QString message;
};

template <typename T>
struct Result {
    ErrorCode code = ErrorCode::StorageError;
    QString message;
    QList<FieldError> fieldErrors;
    std::optional<T> data;

    // 成功时 data 必须有值，失败时 data 必须为空。
    bool ok() const { return code == ErrorCode::Ok; }
};

enum class Sex { Unknown, Male, Female };
enum class AssessmentStatus { Draft, Submitted };
enum class SaveMode { Draft, Submit };

struct Hospital {
    QString hospitalId;
    QString name;
};

struct PatientInput {
    QString patientId;          // 空：新建；非空：修改已有患者。
    QString hospitalId;         // 首次登记医院，创建后保持不变。
    QString localPatientNo;     // 可空；非空时在登记医院内唯一。
    QString name;
    Sex sex = Sex::Unknown;
    QDate birthDate;            // 无效 QDate 表示未知。
};

struct Patient {
    QString patientId;
    QString hospitalId;
    QString localPatientNo;
    QString name;
    Sex sex = Sex::Unknown;
    QDate birthDate;
    QDateTime createdAt;        // UTC，由 B 设置。
    QDateTime updatedAt;
};

struct AssessmentInput {
    QString assessmentId;      // 空：新建；非空：更新已有记录。
    QString patientId;
    QString hospitalId;        // 本次评估医院。
    QString scaleCode;
    QString scaleVersion;
    QDate assessmentDate;
    QJsonObject answers;       // 固定题号映射到答案；未答为 JSON null。
    int expectedRevision = -1;
};

struct Assessment {
    QString assessmentId;
    QString patientId;
    QString hospitalId;
    QString scaleCode;
    QString scaleVersion;
    QDate assessmentDate;
    AssessmentStatus status = AssessmentStatus::Draft;
    QJsonObject answers;
    QDateTime createdAt;
    QDateTime updatedAt;
    int revision = 0;
};

struct PatientFilter {
    QString hospitalId;        // 空表示不限首次登记医院。
    QString nameKeyword;       // 包含匹配；其他编号精确匹配。
    QString localPatientNo;
};

struct AssessmentFilter {
    QString patientId;         // 字符串为空表示不限。
    QString hospitalId;        // 本次评估医院。
    QString scaleCode;
    QDate dateFrom;            // 无效表示无下限；两端均包含。
    QDate dateTo;              // 无效表示无上限。
    std::optional<AssessmentStatus> status; // 无值表示两种状态都包含。
};

struct Statistics {
    int patientCount = 0;      // 匹配记录中不同 patientId 的数量。
    int assessmentCount = 0;
    int draftCount = 0;
    int submittedCount = 0;
    QMap<QString, int> countByScale;
};

struct TransferSummary {
    int hospitalCount = 0;     // 导出：实际导出数；导入：新增数。
    int patientCount = 0;
    int assessmentCount = 0;
    int skippedObjectCount = 0;// 导入时跳过的相同对象总数。
};

// B 实现；A、C调用；初版在同一线程内调用。
class IRecordService {
public:
    virtual ~IRecordService() = default;

    virtual Result<QList<Hospital>> listHospitals() = 0;
    virtual Result<Patient> savePatient(const PatientInput& input) = 0;
    virtual Result<Patient> getPatient(const QString& patientId) = 0;
    virtual Result<QList<Patient>> findPatients(
        const PatientFilter& filter) = 0;

    virtual Result<Assessment> saveAssessment(
        const AssessmentInput& input, SaveMode mode) = 0;
    virtual Result<Assessment> getAssessment(
        const QString& assessmentId) = 0;
    virtual Result<QList<Assessment>> findAssessments(
        const AssessmentFilter& filter) = 0;

    // schemaVersion=1 的 JSON 包；先校验整包，再事务写入。
    virtual Result<TransferSummary> importData(const QString& filePath) = 0;
};

// C 实现，通过 IRecordService 读取数据。
class IReportService {
public:
    virtual ~IReportService() = default;

    virtual Result<Statistics> summarize(const AssessmentFilter& filter) = 0;
    virtual Result<TransferSummary> exportData(
        const AssessmentFilter& filter, const QString& filePath) = 0;
    virtual Result<TransferSummary> exportExcel(
        const AssessmentFilter& filter, const QString& filePath) = 0;
};

} // namespace AdScale
