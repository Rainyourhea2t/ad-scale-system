#include "pages/notice.h"
#include "mainwindow.h"
#include "pages/workstationtheme.h"

class WorkspaceStyle final : public QProxyStyle {
public:
    WorkspaceStyle():QProxyStyle("Fusion"){}
    void drawPrimitive(PrimitiveElement element,const QStyleOption *option,QPainter *painter,
                       const QWidget *widget=nullptr)const override{
        if(element==PE_FrameFocusRect && !(option->state & State_KeyboardFocusChange))return;
        QProxyStyle::drawPrimitive(element,option,painter,widget);
    }
};
#include "demo/clinicdemo.h"
#include "demo/trialsession.h"
#include "demo/demorecordservice.h"
#include "storage/database.h"
#include "storage/recordservice.h"
#include <QApplication>
#include <QCommandLineParser>
#include <QFont>
#include <QFontDatabase>
#include <QPushButton>
#include <QTimer>
#include <QMessageBox>
#include <memory>
#include <QLockFile>
#include <QTranslator>

class ButtonTranslations final : public QTranslator {
public:
    bool isEmpty() const override {return false;}
    QString translate(const char *context,const char *source,const char *,int) const override{
        if(qstrcmp(context,"QPlatformTheme") && qstrcmp(context,"QDialogButtonBox") &&
           qstrcmp(context,"QMessageBox"))return {};
        static const QMap<QString,QString> labels{{"OK","确定"},{"Cancel","取消"},{"Close","关闭"},
            {"Yes","是"},{"No","否"},{"Save","保存"},{"Open","打开"},{"Retry","重试"}};
        return labels.value(QString::fromUtf8(source).remove('&'));
    }
};

int main(int argc, char* argv[])
{
    QApplication app(argc, argv);
    ButtonTranslations translations;
    app.installTranslator(&translations);
    QApplication::setApplicationName(QStringLiteral("AdScaleSystem"));
    QApplication::setApplicationDisplayName(QStringLiteral("认知量表录入系统"));
    QApplication::setOrganizationName(QStringLiteral("SoftwareEngineeringGroup"));

    if(app.platformName()=="offscreen"){
        QFontDatabase::addApplicationFont("C:/Windows/Fonts/msyh.ttc");
        QFontDatabase::addApplicationFont("C:/Windows/Fonts/msyhbd.ttc");
    }
    QFont font = app.font();
    font.setPointSize(11);
    app.setFont(font);
    app.setStyle(new WorkspaceStyle);
    app.setStyleSheet(workstationTheme());

    QCommandLineParser parser;
    const QCommandLineOption demoOption(QStringLiteral("demo"),
        QStringLiteral("用虚构数据演示查询与导出。"));
    const QCommandLineOption seedDemoOption(QStringLiteral("seed-demo"),
        QStringLiteral("在本地数据库中添加演示医院后退出。"));
    parser.addOption(demoOption);
    parser.addOption(seedDemoOption);
    parser.addOption(QCommandLineOption("clinic-demo","打开独立的虚构临床工作台"));
    parser.addOption(QCommandLineOption("trial","在临时副本中体验，正常退出时清理"));
    parser.addOption(QCommandLineOption("check-install","仅在临时目录检查安装完整性"));
    parser.addOption(QCommandLineOption("archive-clinic-demo","将演示库整体移至同目录的时间戳备份，不删除数据"));
    parser.process(app);
    if(parser.isSet("check-install")){
        if(parser.optionNames().size()!=1)return 2;
        QTemporaryDir probe;
        if(!probe.isValid() || !initializeDatabase(probe.path()))return 5;
        bool valid=QFile::exists(":/manual.md") && AdScale::ScaleCatalog::codes().size()==21;
        for(auto code:AdScale::ScaleCatalog::codes())
            valid &= !AdScale::ScaleCatalog::resolve(code)["fields"].toArray().isEmpty();
        QSqlDatabase::database("adscale").close();
        QSqlDatabase::removeDatabase("adscale");
        return valid?0:6;
    }
    const bool trial=parser.isSet("trial");
    if(trial && (parser.optionNames().size()!=1 || !parser.positionalArguments().isEmpty())) return 2;
    std::unique_ptr<TrialSession> session;
    std::unique_ptr<QLockFile> databaseLock;
    if(!trial && (!parser.isSet(demoOption) || parser.isSet(seedDemoOption))){
        const bool fixture=parser.isSet("clinic-demo") || parser.isSet("archive-clinic-demo");
        QString base=QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
        if(!fixture && !qEnvironmentVariableIsEmpty("AD_SCALE_DATA_DIR"))base=qEnvironmentVariable("AD_SCALE_DATA_DIR");
        if(base.isEmpty() || !QDir().mkpath(base))return 3;
        databaseLock=std::make_unique<QLockFile>(QDir(base).filePath(fixture?"clinic-demo-v3.lock":"ad-scale.lock"));
        databaseLock->setStaleLockTime(0);
        if(!databaseLock->tryLock()){
            Notice::warning(nullptr,"无法独占数据库","请关闭使用同一数据库的其他窗口，并检查目录权限。");
            return 3;
        }
    }
    if(parser.isSet("archive-clinic-demo")){
        if(parser.isSet("clinic-demo") || parser.isSet(seedDemoOption) || parser.isSet(demoOption))return 2;
        const auto path=clinicDemoDirectory();
        QFile mark(path+"/fixture-v1");
        if(QFileInfo(path).isSymLink() || !mark.open(QIODevice::ReadOnly)
            || mark.readAll()!="AD-course-1" || !QFileInfo::exists(path+"/ad-scale.db"))return 3;
        mark.close();
        return QDir().rename(path,path+"-backup-"+QDateTime::currentDateTimeUtc().toString("yyyyMMddHHmmsszzz"))?0:4;
    }
    const bool clinic=trial || parser.isSet("clinic-demo");
    if(clinic){
        if(parser.isSet(seedDemoOption) || parser.isSet(demoOption))return 2;
        try {
            if(trial){
                session=std::make_unique<TrialSession>();
                session->open(clinicDemoDirectory());
            }else openClinicDemo();
        }
        catch(const QString &error){
#ifdef AD_WORKSTATION_TESTS
            if(qEnvironmentVariableIsSet("AD_DEMO_SMOKE")){
                QFile log(qEnvironmentVariable("AD_DEMO_SMOKE")+".log");
                if(log.open(QIODevice::WriteOnly))log.write(error.toUtf8());
                return 1;
            }
#endif
            Notice::critical(nullptr,"演示库错误",error);return 1;}
    }

    const bool demo = parser.isSet(demoOption);
    const bool seedDemo = parser.isSet(seedDemoOption);
    if (!clinic && (!demo || seedDemo) && !initializeDatabase()) {
        Notice::critical(nullptr, QStringLiteral("错误"),
            QStringLiteral("数据库初始化失败，程序无法启动。"));
        return 1;
    }
    if (seedDemo) {
        try{if(Access::run("SELECT 1 FROM accounts").next())return 2;}catch(...){return 2;}
        return seedDemoHospitals() ? 0 : 1;
    }

    for(;;){
    if(!demo){
        try{if(!Research::authenticate(clinic,trial))return 0;}
        catch(const QString &e){Notice::critical(nullptr,"登录失败",e);return 3;}
    }
    std::unique_ptr<AdScale::IRecordService> records;
    if (demo) {
        records = std::make_unique<AdScale::DemoRecordService>();
    } else {
        records = std::make_unique<AdScale::RecordService>();
    }
    MainWindow window(nullptr, records.get(), demo);
    if(trial) window.setWindowTitle("临时体验 · 正常退出后清理   /   "+window.windowTitle());
    else if(clinic) window.setWindowTitle("虚构演示库   /   "+window.windowTitle());
    window.show();
#ifdef AD_WORKSTATION_TESTS
    if(clinic && qEnvironmentVariableIsSet("AD_DEMO_SMOKE")){
        window.resize(qEnvironmentVariable("AD_WIDTH","1320").toInt(),800);
        QTimer::singleShot(400,&window,[&]{
            auto prefix=qEnvironmentVariable("AD_DEMO_SMOKE");
            bool ok=window.grab().save(prefix);
            for(auto b:window.findChildren<QPushButton*>("nav")){
                if(b->objectName()!="nav" || b->text()=="医生工作台")continue;
                b->click();
                QApplication::processEvents();
                ok &= window.grab().save(prefix+"-"+b->text()+".png");
            }
            app.exit(ok?0:3);
        });
    }
#endif
    auto result=app.exec();
    if(result!=42)return result;
    Access::login.clear();
    }
}
