#include "database.h"

#include <QDebug>
#include <QDir>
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

    // 建表语句作为 Qt 资源打包进程序，当前文件仅包含一条语句。
    QFile schemaFile(QStringLiteral(":/storage/schema.sql"));
    if (!schemaFile.open(QIODevice::ReadOnly | QIODevice::Text)) {
        qWarning() << "无法读取建表语句：" << schemaFile.errorString();
        return false;
    }

    QSqlQuery query(db);
    if (!query.exec(QString::fromUtf8(schemaFile.readAll()))) {
        qWarning() << "创建医院表失败：" << query.lastError().text();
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
    return true;
}
