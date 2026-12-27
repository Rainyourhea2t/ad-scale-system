#pragma once
#include "clinicdemo.h"
#include <QScopeGuard>
#ifdef Q_OS_WIN
#include <qt_windows.h>
#endif

// Own the named connection until all windows and record services have gone away.
class TrialSession final {
    QTemporaryDir directory{QDir::temp().filePath("AdScale-trial-XXXXXX")};
    bool ownsConnection=false;

    void snapshot(const QString &source) {
        const QString file=source+"/ad-scale.db";
        QFile marker(source+"/fixture-v1");
        if(QFileInfo(source).isSymbolicLink() || QFileInfo(source).isJunction()
            || QFileInfo(file).isSymLink() || !QFileInfo(file).isFile()
            || !marker.open(QIODevice::ReadOnly) || marker.read(12)!="AD-course-1")
            throw QString("演示库标记或文件异常，已停止临时体验。");
#ifdef Q_OS_WIN
        // Hold a deny-write/delete handle throughout the copy. Never open the
        // source via SQLite: even opening it may recover a journal or create SHM.
        const auto name=QDir::toNativeSeparators(file).toStdWString();
        HANDLE lock=CreateFileW(name.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,
                                OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
        if(lock==INVALID_HANDLE_VALUE)
            throw QString("无法只读复制演示库，请先关闭临床演示窗口并检查读取权限。");
        auto unlock=qScopeGuard([lock]{CloseHandle(lock);});
        for(auto suffix:{"-wal","-shm","-journal"})
            if(QFileInfo::exists(file+suffix))
                throw QString("演示库存在日志文件，请先正常打开并退出临床演示，再试一次。");
        QFile db(file);
        if(!db.open(QIODevice::ReadOnly) || db.read(16)!=QByteArray("SQLite format 3\0",16)
           || !QFile::copy(file,directory.filePath("ad-scale.db")))
            throw QString("演示库格式异常或无法创建副本，已停止临时体验。");
#else
        throw QString("当前平台暂不支持安全复制演示库。");
#endif
    }
public:
    QString path() const {return directory.path();}
    void open(const QString &source){
        if(!directory.isValid() || path().isEmpty() || QSqlDatabase::contains("adscale"))
            throw QString("无法建立独立临时环境，已停止启动。");
        const bool existing=QFileInfo::exists(source);
        if(existing) snapshot(source);
        ownsConnection=true;
        if(!initializeDatabase(path()))throw QString("初始化临时数据库失败。");
        if(!existing){
            AdScale::RecordService records;
            Research::seed(records);
        }
        if(!Access::run("SELECT 1 FROM accounts").next())
            throw QString("临时库缺少演示账号，已停止启动。");
    }
    ~TrialSession(){
        if(ownsConnection && QSqlDatabase::contains("adscale")){
            QSqlDatabase::database("adscale",false).close();
            QSqlDatabase::removeDatabase("adscale");
        }
        if(directory.isValid() && !directory.remove())
            qWarning()<<"未能清理临时体验目录"<<path();
    }
};
