#pragma once
#include <QSqlDatabase>
#include <QString>
#include <QStringList>
namespace Unified {
QString exportDatabase(QSqlDatabase source, const QStringList &ids, const QString &path);
// Caller owns the transaction. A nonempty error requires rollback.
QString install(QSqlDatabase db);
QString sync(QSqlDatabase db, const QString &id);
QString changeState(QSqlDatabase db, const QString &id, int expected, bool active);
}
