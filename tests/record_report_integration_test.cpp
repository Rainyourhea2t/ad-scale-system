#include <QFontDatabase>
#include "mainwindow.h"
#include "pages/searchpage.h"
#include "reports/reportservice.h"
#include "storage/database.h"
#include "storage/recordservice.h"

#include <QApplication>
#include <QComboBox>
#include <QDebug>
#include <QDialog>
#include <QLineEdit>
#include <QListWidget>
#include <QRadioButton>
#include <QCheckBox>
#include <QMessageBox>
#include <QSqlQuery>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QProcess>
#include <QPushButton>
#include <QSqlDatabase>
#include <QStackedWidget>
#include "storage/workflow.h"
QWidget *createEntry(QWidget *,AdScale::IRecordService &);
#include <QTableWidget>
#include <QTemporaryDir>
#include <QTextEdit>
#include <QTimer>
#include <xlsxdocument.h>
#include <stdexcept>

using namespace AdScale;

namespace {
void expect(bool condition, const char* message)
{
    if (!condition) throw std::runtime_error(message);
}

template<typename T> T require(const Result<T>& result)
{
    if (!result.ok() || !result.data) throw std::runtime_error(result.message.toStdString());
    return *result.data;
}

QJsonObject completeAnswers()
{
    // Synthetic input, not clinical data. The optional total stays unanswered.
    return {{"1", 0}, {"3-2", 0}, {"4-1", 0}, {"4-2", 0}, {"4-3", 0}, {"4-4", 0},
        {"4-5", 0}, {"4-6", 0}, {"5", 0}, {"6-1", 0}, {"6-2", 0}, {"6-3", 0},
        {"7-1", 0}, {"8-2", 0}, {"9-1", 0}, {"9-2", 0}, {"9-3", 0}, {"9-4", 0},
        {"10-1", 0}, {"10-2", 0}, {"T01", "09:00"}, {"T02", "09:20"}};
}

template<typename T> T* byAccessibleName(QWidget& parent, const QString& name)
{
    for (auto* widget : parent.findChildren<T*>()) {
        if (widget->accessibleName() == name) return widget;
    }
    throw std::runtime_error("missing accessible widget");
}

QPushButton* button(QWidget& parent, const QString& text)
{
    for (auto* widget : parent.findChildren<QPushButton*>()) {
        if (widget->text() == text) return widget;
    }
    throw std::runtime_error("missing action button");
}

void verifyIntegration(RecordService& records, const QString& patientId,
    const QString& submittedId, const QString& draftId)
{
    const auto patient = require(records.getPatient(patientId));
    expect(patient.localPatientNo == QStringLiteral("0001"), "patient number lost leading zeros");
    const auto submitted = require(records.getAssessment(submittedId));
    const auto draft = require(records.getAssessment(draftId));
    expect(submitted.status == AssessmentStatus::Submitted && submitted.answers.value("1").toInt(-1) == 0
        && submitted.answers.value("S01").isNull(), "submitted answers changed after storage");
    expect(draft.status == AssessmentStatus::Draft && !draft.assessmentDate.isValid()
        && draft.answers.value("1").toInt(-1) == 0 && draft.answers.value("3-2").isNull(),
        "draft zero/null/date did not survive storage");

    ReportService reports(records);
    const auto all = require(reports.summarize({}));
    expect(all.patientCount == 2 && all.assessmentCount == 3 && all.draftCount == 2
        && all.submittedCount == 1 && all.countByScale.value("MOCAB") == 3,
        "real database statistics differ from saved records");
    AssessmentFilter filter;
    filter.patientId = patientId;
    filter.hospitalId = QStringLiteral("DEMO-H002");
    filter.scaleCode = QStringLiteral("MOCAB");
    filter.status = AssessmentStatus::Submitted;
    filter.dateFrom = filter.dateTo = QDate(2020, 1, 10);
    const auto matching = require(records.findAssessments(filter));
    expect(matching.size() == 1 && matching.first().assessmentId == submittedId,
        "combined storage filter did not select submitted assessment");
    const auto counts = require(reports.summarize(filter));
    expect(counts.patientCount == 1 && counts.assessmentCount == 1 && counts.submittedCount == 1,
        "filtered report counts differ from storage results");

    QTemporaryDir exports(QDir::current().filePath(QStringLiteral("integration-export-XXXXXX")));
    expect(exports.isValid(), "cannot create temporary export directory");
    const auto jsonPath = exports.filePath(QStringLiteral("records.json"));
    const auto jsonSummary = require(reports.exportData(filter, jsonPath));
    expect(jsonSummary.hospitalCount == 2 && jsonSummary.patientCount == 1
        && jsonSummary.assessmentCount == 1, "export lost registration or assessment hospital");
    QFile jsonFile(jsonPath);
    expect(jsonFile.open(QIODevice::ReadOnly), "cannot open exported JSON");
    const auto json = QJsonDocument::fromJson(jsonFile.readAll()).object();
    const auto exported = json.value("assessments").toArray();
    expect(json.value("schemaVersion").toInt() == 1 && exported.size() == 1
        && exported.first().toObject().value("assessmentId").toString() == submittedId
        && exported.first().toObject().value("answers").toObject() == submitted.answers
        && json.value("patients").toArray().first().toObject().value("patientId").toString() == patientId,
        "JSON export changed stored IDs or answers");
    const auto excelPath = exports.filePath(QStringLiteral("records.xlsx"));
    const auto excelSummary = require(reports.exportExcel(filter, excelPath));
    expect(excelSummary.assessmentCount == jsonSummary.assessmentCount, "Excel/JSON counts differ");
    QXlsx::Document workbook(excelPath);
    expect(workbook.load() && workbook.selectSheet(QStringLiteral("查询明细")), "cannot read exported workbook");
    expect(workbook.read(2, 1).toString() == submittedId && workbook.read(2, 3).toString() == "0001"
        && workbook.read(2, 5).toString() == "DEMO-H001"
        && workbook.read(2, 7).toString() == "DEMO-H002" && !workbook.read(3, 1).isValid(),
        "Excel identifiers or hospital references differ from database");
    int scoreColumn = 0;
    int totalColumn = 0;
    for (int column = 14; column < 40; ++column) {
        const auto header = workbook.read(1, column).toString();
        if (header == "MOCAB / 1.0 / 1") scoreColumn = column;
        if (header == "MOCAB / 1.0 / S01") totalColumn = column;
    }
    expect(scoreColumn && totalColumn && workbook.read(2, scoreColumn).isValid()
        && workbook.read(2, scoreColumn).toDouble() == 0 && !workbook.read(2, totalColumn).isValid(),
        "Excel lost distinction between zero and unanswered total");

    MainWindow window(nullptr, &records, false);
    auto* tabs = window.findChild<QStackedWidget*>(QStringLiteral("workspacePages"));
    expect(tabs && tabs->count() >= 3, "main window pages missing");
    auto* search = dynamic_cast<SearchPage*>(tabs->widget(2));
    expect(search, "query page missing");
    tabs->setCurrentIndex(2); // Exercises the real MainWindow refresh connection.
    auto* table = byAccessibleName<QTableWidget>(*search, QStringLiteral("评估记录列表"));
    expect(table->rowCount() == 3, "query tab did not load real database records");
    auto* hospital = byAccessibleName<QComboBox>(*search, QStringLiteral("评估医院"));
    auto* state = byAccessibleName<QComboBox>(*search, QStringLiteral("状态"));
    hospital->setCurrentIndex(hospital->findData(QStringLiteral("DEMO-H002")));
    state->setCurrentIndex(state->findData(static_cast<int>(AssessmentStatus::Submitted)));
    auto* exportButton = button(*search, QStringLiteral("导出 Excel…"));
    expect(table->rowCount() == 0 && !exportButton->isEnabled(), "changed filters left stale exports enabled");
    button(*search, QStringLiteral("查询"))->click();
    expect(table->rowCount() == 1 && table->item(0, 0)->data(Qt::UserRole).toString() == submittedId
        && table->item(0, 1)->text() == patient.name && exportButton->isEnabled(),
        "query page did not use filtered real records");

    table->selectRow(0);
    bool detailsMatch = false;
    QTimer::singleShot(0, &window, [&] {
        auto* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
        if (!dialog) return;
        const auto* answerText = dialog->findChild<QTextEdit*>();
        detailsMatch = answerText
            && QJsonDocument::fromJson(answerText->toPlainText().toUtf8()).object() == submitted.answers;
        dialog->reject();
    });
    button(*search, QStringLiteral("查看详情…"))->click();
    expect(detailsMatch, "detail dialog differs from persisted answers");

    // Exercise C's existing import action against B's real importer, not a demo service.
    const auto importPath = exports.filePath(QStringLiteral("all-records.json"));
    require(reports.exportData({}, importPath));
    bool fileSelected = false;
    QTimer::singleShot(0, &window, [&] {
        auto* dialog = qobject_cast<QFileDialog*>(QApplication::activeModalWidget());
        if (!dialog) return;
        dialog->selectFile(importPath);
        fileSelected = QMetaObject::invokeMethod(dialog, "accept", Qt::DirectConnection);
    });
    button(*search, QStringLiteral("导入数据…"))->click();
    bool importReported = false;
    for (auto* label : search->findChildren<QLabel*>()) {
        if (label->text().contains(QStringLiteral("导入完成"))
            && label->text().contains(QStringLiteral("跳过相同对象 7 个"))) importReported = true;
    }
    expect(fileSelected && importReported && table->rowCount() == 1
        && require(reports.summarize({})).assessmentCount == 3,
        "query page import action failed to report duplicates or preserve filtered results");

    QSqlDatabase::database(QStringLiteral("adscale"), false).close();
    expect(!search->refresh() && table->rowCount() == 0 && !exportButton->isEnabled(),
        "failed refresh left old records or exports available");
}
} // namespace

void testEntry(RecordService &records)
{
    MainWindow window(nullptr,&records,false);
    window.show();
    auto tabs=window.findChild<QStackedWidget*>("workspacePages");
    QTimer::singleShot(0,[]{
        auto d=QApplication::activeModalWidget();
        d->findChild<QLineEdit*>("patientName")->setText("测试患者");
        button(*d,"保存患者")->click();
    });
    button(window,"＋  新建患者")->click();
    expect(require(records.findPatients({})).size()==1,"patient UI");
    auto page=createEntry(tabs,records);
    tabs->addWidget(page);
    tabs->setCurrentWidget(page);
    auto scale=page->findChild<QComboBox*>("entryScale");
    expect(scale && scale->count()==21,"missing scales");
    for (int index=0;index<scale->count();++index) {
        const auto code=scale->itemData(index).toString();
        qInfo()<<"Testing form"<<code;
        scale->setCurrentIndex(scale->findData(code));
        for (bool submit:{false,true}) {
            bool completed=false;
            QTimer::singleShot(0,[&] {
                auto dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget());
                if (!dialog) return;
                if (!submit && code=="MOCAB")
                {
                    dialog->resize(1320,820);
                    for (auto b:dialog->findChildren<QPushButton*>())
                        if (b->text()=="展开摘要") b->click();
                    button(*dialog,"1")->click();
                    expect(dialog->findChild<QLineEdit*>("1")->text()=="1","quick score missing");
                    dialog->findChild<QLineEdit*>("3-2")->setText("2");
                    button(*dialog,"定位未填必填项")->click();
                    QApplication::processEvents();
                    if (qEnvironmentVariableIsSet("AD_CAPTURE"))
                        dialog->grab().save(qEnvironmentVariable("AD_CAPTURE")+code+".png");
                }
                QFile file(":/storage/scales/"+code.toLower()+"-1.0.json");
                if (!file.open(QIODevice::ReadOnly)) { dialog->reject(); return; }
                const auto fields=QJsonDocument::fromJson(file.readAll()).object()["fields"].toArray();
                for (auto item:fields) {
                    auto f=item.toObject();
                    const auto id=f["id"].toString();
                    if (!f["required"].toBool() && id!="S01") continue;
                    if (auto combo=dialog->findChild<QComboBox*>(id)) {
                        combo->setCurrentIndex(1);
                    } else if (auto line=dialog->findChild<QLineEdit*>(id)) {
                        if (!line->isEnabled()) continue;
                        if (submit && line->text().isEmpty()) { dialog->reject(); return; }
                        if (!line->text().isEmpty()) continue;
                        if (f["type"]=="number") {
                            double n=f["minimum"].toDouble();
                            if (code=="EHI" && id.endsWith(".R")) n=2;
                            if (code=="EHI" && id=="S01") n=100;
                            line->setText(QString::number(n));
                        } else if (f["type"]=="time") line->setText("09:00");
                        else if (f["type"]=="date") line->setText("2020-01-01");
                        else line->setText(id=="P02"?"000000000000000000":"测试");
                    }
                }
                if (code=="BNT") {
                    auto raw=dialog->findChild<QWidget*>("paper.bnt.cards[item_01].spontaneous");
                    auto choice=dialog->findChild<QComboBox*>("paper.bnt.cards[item_01].recognition");
                    if (!raw || !choice) { dialog->reject();return; }
                    auto text=raw->findChild<QLineEdit*>();
                    auto reviewed=raw->findChildren<QCheckBox*>().last();
                    if (!submit) {
                        text->setText("树");
                        reviewed->setChecked(true);
                        choice->setCurrentIndex(2);
                    } else if (text->text()!="树" || !reviewed->isChecked() || choice->currentIndex()!=2) {
                        dialog->reject();return;
                    }
                }
                if (code=="AVLTH" || code=="ECOG") {
                    auto part=dialog->findChild<QLineEdit*>(code=="AVLTH"?"paper.avlt.n7_left":"paper.ecog.item_sum");
                    if (!part || (submit && part->text()!="0")) { dialog->reject();return; }
                    part->setText("0");
                }
                QTimer::singleShot(2000,dialog,[dialog] {
                    if (auto msg=qobject_cast<QMessageBox*>(QApplication::activeModalWidget())) {
                        qWarning()<<msg->text();
                        msg->reject();
                    }
                    dialog->reject();
                });
                if (submit) QTimer::singleShot(0,dialog,[] {
                    auto box=qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
                    if (box && box->windowTitle()=="确认提交") box->button(QMessageBox::Yes)->click();
                });
                button(*dialog,submit?"正式提交":"保存草稿")->click();
                completed=dialog->result()==QDialog::Accepted;
            });
            if (submit) page->findChild<QListWidget*>()->setCurrentRow(0);
            button(*page,submit?"继续草稿 / 查看已提交记录":"开始新评估")->click();
            expect(completed,"entry dialog failed");
        }
    }
    tabs->setCurrentIndex(2);
    QSqlQuery query(QSqlDatabase::database("adscale"));
    expect(query.exec("SELECT count(*) FROM scale_response") && query.next() && query.value(0).toInt()==24,"missing public records");
    auto saved=require(records.findAssessments({}));
    expect(saved.size()==21,"duplicate assessments");
    Workflow flow({"local",saved.first().hospitalId,true});
    auto id=flow.create(saved.first().patientId,"自定义评估",QDate::currentDate(),ScaleCatalog::codes());
    auto task=flow.list({},id).first();
    for(auto &part:task.items){
        for(auto &r:saved)if(r.scaleCode==part.input.scaleCode)part.input.answers=r.answers;
        flow.save(id,part,false);
        flow.save(id,part,true);
    }
    flow.submit(task);
    expect(flow.list().first().done()==21,"21 scale task");
    expect(query.exec("SELECT count(*) FROM scale_response") && query.next() && query.value(0).toInt()==24,"task leaked into public");

}

void workflowTest(RecordService &records){
    auto id=require(records.savePatient({{},"DEMO-H001","A1001","虚构患者甲",Sex::Unknown,{}})).patientId;
    auto reject=[](auto func){try{func();}catch(const QString&){return;}throw std::runtime_error("expected rejection");};
    Workflow flow({"local","DEMO-H001",true});
    Workflow other({"local","DEMO-H002",true});
    Workflow locked({"viewer","DEMO-H001",false});
    auto create=[&](Workflow &svc){return svc.create(id,"首次评估",QDate::currentDate(),{"MOCAB","ESS"},"组合");};
    reject([&]{create(other);});reject([&]{create(locked);});
    auto key=create(flow);
    reject([&]{create(flow);});
    expect(flow.list().size()==1 && other.list().isEmpty() && flow.templates()["组合"].size()==2,"scope or rollback");
    auto t=flow.list().first();
    reject([&]{flow.submit(t);});
    auto stale=t.items[0];
    auto &first=t.items[0];
    first.input.answers={{"1",0}};
    flow.save(key,first,false);
    reject([&]{flow.save(key,stale,false);});
    reject([&]{other.save(key,first,false);});
    reject([&]{flow.save(key,first,true);});
    QSqlQuery q(QSqlDatabase::database("adscale"));
    expect(q.exec("CREATE TEMP TRIGGER stop_audit BEFORE INSERT ON audit_events BEGIN SELECT RAISE(ABORT,'full'); END"),"inject write fault");
    reject([&]{flow.save(key,first,false);});
    expect(flow.list().first().items.first().rev==1,"failed audit left draft");
    q.exec("DROP TRIGGER stop_audit");
    auto &ess=t.items[1];
    expect(!ScoreEngine::evaluate("ESS","1.0",{}),"missing score");
    for(int i=1;i<=8;++i)ess.input.answers[QString::number(i)]=3;
    expect(ScoreEngine::evaluate("ESS","1.0",ess.input.answers)==24,"max");
    ess.input.answers["1"]=4;
    expect(!ScoreEngine::evaluate("ESS","1.0",ess.input.answers),"range");
    for(int i=1;i<=8;++i)ess.input.answers[QString::number(i)]=0;
    expect(ScoreEngine::evaluate("ESS","1.0",ess.input.answers)==0,"zero");
    flow.save(key,ess,true);
    QSqlDatabase::database("adscale").close();expect(initializeDatabase(),"reopen");
    expect(flow.list().first().items.first().input.answers["1"]==0,"lost zero");
    MainWindow w(nullptr,&records,false);w.resize(1320,800);w.show();
    auto grab=[](QWidget *widget,QString file){
        QApplication::processEvents();
        if(qEnvironmentVariableIsSet("AD_CAPTURE"))
            expect(widget->grab().save(qEnvironmentVariable("AD_CAPTURE")+file+".png"),"capture");
    };
    grab(&w,"patients");
    QTimer::singleShot(0,[&]{
        auto d=QApplication::activeModalWidget();
        auto l=d->findChild<QListWidget*>("scalePicker");
        for(int i=0;i<l->count();++i)if(i==0 || i==3)l->item(i)->setCheckState(Qt::Checked);
        grab(d,"create");button(*d,"创建任务")->click();
    });
    button(w,"创建评估任务")->click();
    expect(flow.list().size()==2,"create UI");
    button(w,"草稿管理")->click();grab(&w,"drafts");
    bool autosaved=false;
    QTimer::singleShot(100,[&]{
        auto d=qobject_cast<QDialog*>(QApplication::activeModalWidget());
        d->resize(1320,820);
        for(auto b:d->findChildren<QPushButton*>())if(b->text()=="展开摘要")b->click();
        auto field=d->findChild<QLineEdit*>("3-2");
        field->setText("2");
        QTimer::singleShot(2400,d,[&,d]{
            auto draft=flow.list({},key).first().items.first();
            autosaved=draft.input.answers["3-2"]==2;
            grab(d,"editor");
            d->reject();
        });
    });
    button(w,"打开量表")->click();expect(autosaved,"autosave failed");
    bool switched=false;
    QTimer::singleShot(80,[&]{
        auto d=qobject_cast<QDialog*>(QApplication::activeModalWidget());
        auto field=d->findChild<QLineEdit*>("3-2");
        if(!field || field->text()!="2"){d->reject();return;}
        field->setText("1");
        auto nav=d->findChild<QListWidget*>();
        for(int n=0;n<nav->count();++n)if(nav->item(n)->data(Qt::UserRole)=="ESS"){
            QTimer::singleShot(80,[&]{
                auto next=qobject_cast<QDialog*>(QApplication::activeModalWidget());
                switched=next && next->findChild<QLineEdit*>("8") && flow.list({},key).first().items.first().input.answers["3-2"]==1;
                if(next)next->reject();
            });
            nav->itemActivated(nav->item(n));return;
        }
        d->reject();
    });
    button(w,"打开量表")->click();expect(switched,"switch failed");
    t=flow.list({},key).first();
    t.items[0].input.answers=completeAnswers();
    flow.save(key,t.items[0],true);
    flow.submit(t);
    reject([&]{flow.submit(t);});reject([&]{flow.save(key,t.items[0],false);});
    QSqlQuery check(QSqlDatabase::database("adscale"));
    expect(check.exec("SELECT count(*) FROM scale_response") && check.next() && !check.value(0).toInt(),"early publication");
    expect(!check.exec("DELETE FROM audit_events"),"audit delete");
    button(w,"评估任务")->click();grab(&w,"tasks");
    button(w,"量表目录")->click();grab(&w,"catalog");
    button(w,"查询与统计")->click();grab(&w,"search");
}

int main(int argc, char* argv[])
{
    qputenv("QT_FORCE_STDERR_LOGGING", "1");
    QApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
    QApplication app(argc, argv);
    if (qEnvironmentVariableIsSet("AD_CAPTURE")) {
        QFontDatabase::addApplicationFont("C:/Windows/Fonts/msyh.ttc");
        QFontDatabase::addApplicationFont("C:/Windows/Fonts/msyhbd.ttc");
    }
    try {
        if(app.arguments().contains("--migration")){
            QTemporaryDir dir;
            expect(dir.isValid(),"temp");
            auto path=dir.filePath("ad-scale.db");
            expect(initializeDatabase(dir.path()),"init");
            RecordService records;
            expect(seedDemoHospitals(),"seed");
            auto patient=require(records.savePatient({{},"DEMO-H001","OLD","旧库演示",Sex::Unknown,{}}));
            auto a=require(records.saveAssessment({{},patient.patientId,patient.hospitalId,"MOCAB","1.0",QDate::currentDate(),completeAnswers()},SaveMode::Submit));
            auto db=QSqlDatabase::database("adscale");
            QSqlQuery q(db);
            for(auto table:{"workflow_version","task_items","tasks","visits","task_templates"})
                expect(q.exec("DROP TABLE "+QString(table)),"prepare legacy");
            db.close();
            expect(initializeDatabase(dir.path()) && initializeDatabase(dir.path()),"migration");
            expect(require(records.getAssessment(a.assessmentId)).answers==a.answers,"lost data");
            QSqlQuery fresh(db);
            expect(fresh.exec("SELECT count(*) FROM task_items WHERE assessment IS NOT NULL") && fresh.next() && fresh.value(0)==1,"duplicate migration");
            fresh.finish();
            expect(fresh.exec("SELECT count(*) FROM scale_response") && fresh.next() && fresh.value(0)==1,"lost public");
            fresh.finish();
            auto backups=QDir(dir.path()).entryList({"*.bak"});
            expect(backups.size()==1,"backup");
            db.close();
            QTemporaryDir restore;
            expect(QFile::copy(dir.filePath(backups.first()),restore.filePath("ad-scale.db")),"restore");
            expect(initializeDatabase(restore.path()) && require(records.getAssessment(a.assessmentId)).answers==a.answers,"restore read");
            db.close();
            return 0;
        }
        if (app.arguments().size() == 5 && app.arguments().at(1) == "--verify-restart") {
            expect(initializeDatabase(), "restart database initialization failed");
            RecordService records;
            verifyIntegration(records, app.arguments().at(2), app.arguments().at(3), app.arguments().at(4));
            qInfo() << "PASS: restarted SQLite records, query UI, reports and exports";
            return 0;
        }
        QTemporaryDir database(QDir::current().filePath(QStringLiteral("integration-db-XXXXXX")));
        expect(database.isValid(), "cannot create temporary database directory");
        qputenv("AD_SCALE_DATA_DIR", QDir::current().relativeFilePath(database.path()).toUtf8());
        expect(initializeDatabase() && seedDemoHospitals(), "database/fixture initialization failed");
        RecordService records;
        if(app.arguments().contains("--workflow")){workflowTest(records);return 0;}
        if (app.arguments().contains("--entry")) {
            testEntry(records);
            QSqlDatabase::database("adscale",false).close();
            return 0;
        }
        PatientInput patient;
        patient.hospitalId = QStringLiteral("DEMO-H001");
        patient.localPatientNo = QStringLiteral("0001");
        patient.name = QStringLiteral("联调虚构患者甲");
        const auto first = require(records.savePatient(patient));
        patient.localPatientNo = QStringLiteral("0002");
        patient.name = QStringLiteral("联调虚构患者乙");
        const auto second = require(records.savePatient(patient));

        AssessmentInput input;
        input.patientId = first.patientId;
        input.hospitalId = QStringLiteral("DEMO-H002");
        input.scaleCode = QStringLiteral("MOCAB");
        input.scaleVersion = QStringLiteral("1.0");
        input.answers = {{"1", 0}};
        const auto initial = require(records.saveAssessment(input, SaveMode::Draft));
        input.assessmentId = initial.assessmentId;
        const auto invalid = records.saveAssessment(input, SaveMode::Submit);
        expect(invalid.code == ErrorCode::ValidationError && !invalid.fieldErrors.isEmpty(),
            "incomplete submission should provide field errors");
        expect(require(records.getAssessment(input.assessmentId)).status == AssessmentStatus::Draft,
            "failed submission changed draft status");
        input.assessmentDate = QDate(2020, 1, 10);
        input.answers = completeAnswers();
        const auto submitted = require(records.saveAssessment(input, SaveMode::Submit));
        expect(submitted.assessmentId == initial.assessmentId && submitted.createdAt == initial.createdAt,
            "draft submission created a duplicate record");
        input.assessmentId.clear();
        input.assessmentDate = QDate();
        input.hospitalId = QStringLiteral("DEMO-H001");
        input.answers = {{"1", 0}};
        const auto draft = require(records.saveAssessment(input, SaveMode::Draft));
        input.assessmentId.clear();
        input.patientId = second.patientId;
        require(records.saveAssessment(input, SaveMode::Draft));

        verifyIntegration(records, first.patientId, submitted.assessmentId, draft.assessmentId);
        QProcess restarted;
        restarted.start(QCoreApplication::applicationFilePath(), {QStringLiteral("--verify-restart"),
            first.patientId, submitted.assessmentId, draft.assessmentId});
        expect(restarted.waitForStarted(10000) && restarted.waitForFinished(30000), "restart test timed out");
        qInfo().noquote() << QString::fromUtf8(restarted.readAllStandardError());
        expect(restarted.exitStatus() == QProcess::NormalExit && restarted.exitCode() == 0,
            "restart integration verification failed");
        qInfo() << "PASS: SQLite -> query page -> statistics -> JSON/Excel, including process restart";
        return 0;
    } catch(const QString &error){qCritical()<<error;return 1;}
    catch (const std::exception& error) {
        qCritical() << "FAIL:" << error.what();
        return 1;
    }
}
