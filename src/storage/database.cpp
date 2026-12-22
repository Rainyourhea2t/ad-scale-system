#include "unified/writer.h"
#include "database.h"
#include <QStringList>
#include <QDebug>
#include <QDir>
#include <QDateTime>
#include <QFile>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QSqlRecord>
#include <QStandardPaths>

bool initializeDatabase()
{
    // 获取本机的应用数据目录。
    // 优先使用本机指定的数据目录；未指定时使用系统默认目录。
    QString dataDir = qEnvironmentVariable("AD_SCALE_DATA_DIR");

    if (dataDir.isEmpty()) {
        dataDir = QStandardPaths::writableLocation(
            QStandardPaths::AppLocalDataLocation);
    }

    // 如果目录不存在，创建它。
    if (dataDir.isEmpty() || !QDir().mkpath(dataDir)) {
        qWarning() << "无法创建数据目录：" << dataDir;
        return false;
    }

    // 数据库文件的位置。
    const QString databasePath = QDir(dataDir).filePath("ad-scale.db");

    // 创建一个名为 adscale 的 SQLite 连接。
    QSqlDatabase db = QSqlDatabase::contains("adscale")
        ? QSqlDatabase::database("adscale", false)
        : QSqlDatabase::addDatabase("QSQLITE", "adscale");

    if (!db.isOpen()) {
        db.setDatabaseName(databasePath);
        if (!db.open()) {
            qWarning() << "数据库打开失败：" << db.lastError().text();
            return false;
        }
    }
    // 开启外键检查：患者所属的医院必须存在。
    QSqlQuery foreignKeyQuery(db);
    if (!foreignKeyQuery.exec(QStringLiteral("PRAGMA foreign_keys = ON"))) {
        qWarning() << "开启外键检查失败："<< foreignKeyQuery.lastError().text();
        return false;
    }

    // 建表语句作为 Qt 资源打包进程序，当前文件仅包含一条语句。
    QSqlQuery version(db);
    bool upgraded=db.tables().contains("unified_version") &&
        version.exec("SELECT 1 FROM unified_version WHERE version='bindings-3'") && version.next();
    version.finish();
    if (db.tables().contains("assessments") && !upgraded) {
        QSqlQuery backup(db);
        if (!backup.prepare("VACUUM INTO ?")) return false;
        backup.addBindValue(databasePath+".pre-unified-"+QDateTime::currentDateTimeUtc().toString("yyyyMMddhhmmsszzz")+".bak");
        if (!backup.exec()) {
            qWarning() << backup.lastError();
            return false;
        }
    }
    QFile schemaFile(QStringLiteral(":/storage/schema.sql"));
    if (!schemaFile.open(QIODevice::ReadOnly | QIODevice::Text)) {
        qWarning() << "无法读取建表语句：" << schemaFile.errorString();
        return false;
    }

    // 读取 schema.sql 中的全部建表语句。
    const QString schemaSql = QString::fromUtf8(schemaFile.readAll());

    //当前文件只放简单的建表语句，每条用分号结束，注释和字符串内容中不要放分号。
    const QStringList statements =
        schemaSql.split(';', Qt::SkipEmptyParts);

    //开始事务：所有建表语句都成功，才保留本次修改。
    if (!db.transaction()) {
        qWarning() << "开始建表事务失败：" << db.lastError().text();
        return false;
    }

    QSqlQuery query(db);

    for (const QString& statement : statements) {
        const QString sql = statement.trimmed();

        if (sql.isEmpty()) {
            continue;
        }

        if (!query.exec(sql)) {
            qWarning() << "执行建表语句失败：" << query.lastError().text();
            db.rollback();
            return false;
        }
    }

    const auto migration = Unified::install(db);
    if (!migration.isEmpty()) {
        qWarning() << migration;
        db.rollback();
        return false;
    }
    if (!db.commit()) {
        qWarning() << "提交建表事务失败：" << db.lastError().text();
        db.rollback();
        return false;
    }

    // CREATE TABLE IF NOT EXISTS 会保留旧表，旧库需要单独把编号列改名。
    const QString hospitalTable = QStringLiteral("hospitals");
    const QString idColumn = QStringLiteral("hospitalId");
    if (!db.record(hospitalTable).contains(idColumn)) {
        const bool renamed = query.exec(QStringLiteral(
            "ALTER TABLE hospitals RENAME COLUMN hospital_id TO hospitalId"));
        // 另一个程序实例也可能刚刚完成改名。
        if (!renamed && !db.record(hospitalTable).contains(idColumn)) {
            qWarning() << "更新医院编号列失败：" << query.lastError().text();
            return false;
        }
    }

    qInfo() << "数据库已打开：" << databasePath;
    qInfo() << "当前数据库中的表：" << db.tables();
    return true;
}

bool seedDemoHospitals()
{
    //使用前面已经打开的数据库连接。
    QSqlDatabase db = QSqlDatabase::database("adscale", false);

    if (!db.isOpen()) {
        qWarning() << "数据库尚未打开，无法添加演示医院";
        return false;
    }

    QSqlQuery query(db);

    //一条SQL添加两家虚构医院。
    //编号已存在时跳过，不重复添加，也不覆盖已有名称。
    const QString sql = QStringLiteral(
        "INSERT INTO hospitals (hospitalId, name) VALUES "
        "('DEMO-H001', '演示医院甲'), "
        "('DEMO-H002', '演示医院乙') "
        "ON CONFLICT(hospitalId) DO NOTHING"
    );

    if (!query.exec(sql)) {
        qWarning() << "添加演示医院失败：" << query.lastError().text();
        return false;
    }

    qInfo() << "新增演示医院数量：" << query.numRowsAffected();
    return true;
}