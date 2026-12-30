#include "pages/workstationtheme.h"
#include "pages/research.h"
#include "demo/trialsession.h"
#include "pages/stepentry.h"
#include "storage/assessmentvalidation.h"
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
#include <QScopeGuard>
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
#include "reports/clinicalreport.h"
QWidget *createEntry(QWidget *,AdScale::IRecordService &);
#include <QTableWidget>
#include <QTemporaryDir>
#include <QTextEdit>
#include <QTextBrowser>
#include <QPlainTextEdit>
#include "storage/unified/writer.h"
#include <QTimer>
#include <xlsxdocument.h>
#include <stdexcept>

using namespace AdScale;
QString editTask(QWidget*,IRecordService&,Workflow&,Task&,QString);

namespace {
void expect(bool condition, const char* message)
{
    if (!condition) { qCritical()<<message; throw std::runtime_error(message); }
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
        if (widget->text() == text || (widget->objectName()=="nav" && widget->accessibleName()==text)) return widget;
    }
    throw std::runtime_error(("missing action button: "+text).toStdString());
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
    search->selectPatient("missing-patient");
    expect(table->rowCount()==0 && !exportButton->isEnabled() && !button(*search,"查看详情…")->isEnabled(),
           "missing patient never falls back to all records");
    search->selectPatient(patientId);
    expect(table->rowCount()==1 && exportButton->isEnabled(),"valid selection restores export");
    // Exercise C's existing import action against B's real importer, not a demo service.
    const auto importPath = exports.filePath(QStringLiteral("all-records.json"));
    require(reports.exportData({}, importPath));
    bool fileSelected = false;
    QTimer::singleShot(0, &window, [&] {
        auto* dialog = qobject_cast<QFileDialog*>(QApplication::activeModalWidget());
        if (!dialog) return;
        dialog->selectFile(importPath);
        fileSelected = QMetaObject::invokeMethod(dialog, "accept", Qt::DirectConnection);
        QTimer::singleShot(0,&window,[]{
            auto preview=QApplication::activeModalWidget();
            if(preview && preview->windowTitle()=="导入预览")button(*preview,"确认导入")->click();
        });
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

    QFile conflict(exports.filePath("conflict.json"));
    expect(conflict.open(QIODevice::WriteOnly),"conflict sample");
    conflict.write(R"({"schemaVersion":1,"hospitals":[{"hospitalId":"DEMO-H002","name":"虚构测试名称"}],"patients":[],"assessments":[]})");
    conflict.close();
    bool conflictShown=false;
    QTimer::singleShot(0,&window,[&]{
        auto picker=qobject_cast<QFileDialog*>(QApplication::activeModalWidget());
        if(!picker)return;
        picker->selectFile(conflict.fileName());
        QMetaObject::invokeMethod(picker,"accept",Qt::DirectConnection);
        QTimer::singleShot(0,&window,[&]{
            auto preview=QApplication::activeModalWidget();
            if(!preview)return;
            auto detail=preview->findChild<QPlainTextEdit*>();
            if(detail){
                auto text=detail->toPlainText();
                conflictShown=text.contains("本地名称") && text.contains("演示医院乙") && text.contains("虚构测试名称")
                    && text.contains("DEMO-H002") && !text.contains("hospitals.");
                for(auto b:preview->findChildren<QPushButton*>())if(b->text()=="确认导入")conflictShown=false;
                if(qEnvironmentVariableIsSet("AD_CAPTURE"))preview->grab().save(qEnvironmentVariable("AD_CAPTURE")+"conflict.png");
            }
            preview->close();
        });
    });
    button(*search,"导入数据…")->click();
    expect(conflictShown,"hospital conflict preview");
    expect(Access::run("SELECT 1 FROM hospitals WHERE hospitalId='DEMO-H002' AND name='演示医院乙'").next(),"conflict changed hospital");

    for(auto check:search->findChildren<QCheckBox*>())check->setChecked(true);
    button(*search,"重置")->click();
    expect(hospital->currentIndex()==0 && state->currentIndex()==0 && table->rowCount()==0 &&
           !exportButton->isEnabled() && !search->findChild<QLabel*>("queryPlaceholder")->isHidden(),
           "reset clears active results and asks for a fresh query");
    for(auto check:search->findChildren<QCheckBox*>())expect(!check->isChecked(),"date restriction cleared");
    button(*search,"查询")->click();
    expect(table->rowCount()==3 && exportButton->isEnabled() &&
           search->findChild<QLabel*>("queryPlaceholder")->isHidden(),"reset query restores full authorized results");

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
    bool manualOk=false;
    QTimer::singleShot(0,&window,[&]{
        auto d=QApplication::activeModalWidget();
        auto chapters=d->findChild<QListWidget*>();
        auto view=d->findChild<QTextBrowser*>();
        auto search=d->findChild<QLineEdit*>();
        if(chapters && chapters->count()==7 && view && search){
            bool linked=true;
            for(int i=0;i<7;++i){
                chapters->setCurrentRow(i);
                linked &= view->textCursor().block().text()==chapters->item(i)->text();
            }
            search->setText("不存在的测试词XYZ");
            search->returnPressed();
            bool miss=false;
            for(auto label:d->findChildren<QLabel*>())miss|=label->text().contains("未找到");
            chapters->setCurrentRow(5);
            search->setText("临时体验");
            search->returnPressed();
            auto first=view->textCursor().position();
            search->returnPressed();
            manualOk=linked && miss && view->textCursor().selectedText()=="临时体验" && first!=view->textCursor().position();
            if(qEnvironmentVariableIsSet("AD_CAPTURE"))d->grab().save(qEnvironmentVariable("AD_CAPTURE")+"manual.png");
        }
        d->close();
    });
    auto help=window.findChild<QPushButton*>("helpCenter");
    expect(help,"manual entry");help->click();
    expect(manualOk,"manual chapters and search");
    for(bool family:{false,true}){
        QLineEdit first,second;
        first.setObjectName("1");second.setObjectName("2");
        StepEntry::Editors controls{{"1",&first},{"2",&second}};
        auto answer=[](QLineEdit &line){
            return line.text().isEmpty()?QJsonValue():QJsonValue(line.text());
        };
        StepEntry::Readers read{{"1",[&]{return answer(first);}},{"2",[&]{return answer(second);}}};
        QString code=family?"FAQ":"ESS";
        auto fields=ScaleCatalog::resolve(code)["fields"].toArray();
        fields=QJsonArray{fields[0],fields[1]};
        StepEntry::Steps view(&window,code,true,true,fields,controls,read,nullptr);
        expect(view.start(),"guided start");
        view.show();
        QApplication::processEvents();
        expect(!view.isFullScreen() && !(view.windowFlags() & Qt::FramelessWindowHint)
               && view.width()<=640 && view.height()<=520,"guided dialog size");
        view.findChild<QPushButton*>("answer-0")->click();
        button(view,"下一题")->click();
        for(auto option:view.findChildren<QPushButton*>())
            if(option->isVisible() && option->objectName()==(family?"answer-NA":"answer-3"))option->click();
        expect(first.text()=="0" && second.text()==(family?"NA":"3"),"guided mapping");
        button(view,"上一题")->click();
        button(view,"清除本题")->click();
        expect(first.text().isEmpty() && !second.text().isEmpty(),"guided clear");
        button(view,"交回评估员")->click();
        expect(!view.isVisible() && view.result()==QDialog::Accepted,"demo handoff");
        view.show();
        expect(view.close() && !view.isVisible(),"demo title bar close");
        StepEntry::Steps formal(&window,code,true,false,fields,controls,read,nullptr);
        expect(formal.start(),"formal start");
        formal.show();
        QTimer::singleShot(0,[]{
            auto prompt=qobject_cast<QInputDialog*>(QApplication::activeModalWidget());
            expect(prompt && prompt->textValue().isEmpty(),"formal password must be empty");
            prompt->reject();
        });
        button(formal,"交回评估员")->click();
        expect(formal.isVisible(),"formal handoff cancelled");
        formal.hide();
    }
    for (int index=0;index<scale->count();++index) {
        const auto code=scale->itemData(index).toString();
        qInfo()<<"Testing form"<<code;
        scale->setCurrentIndex(scale->findData(code));
        for (bool submit:{false,true}) {
            bool completed=false;
            QTimer::singleShot(0,[&] {
                auto dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget());
                if (!dialog) return;
                if(!submit){
                    auto open=dialog->findChild<QPushButton*>("guidedEntry");
                    expect(open && open->isEnabled(),"missing guided action");
                    for(int pass=0;pass<(code=="SCD"?2:1);++pass){
                        bool visited=false;
                        QTimer::singleShot(0,[&]{
                            auto popup=qobject_cast<QDialog*>(QApplication::activeModalWidget());
                            const bool self=StepEntry::respondent(code) || (code=="SCD" && pass);
                            expect(popup && popup!=dialog && popup->isFullScreen()==self,"guided popup");
                            {
                                bool correct=false;
                                int choices=0;
                                for(auto b:popup->findChildren<QPushButton*>())
                                    if(b->isVisible() && b->property("answer").isValid())++choices;
                                QTimer::singleShot(0,popup,[&]{
                                    auto help=QApplication::activeModalWidget();
                                    auto text=help->findChild<QTextBrowser*>();
                                    auto s=text?text->toPlainText():QString();
                                    correct=s.contains(code) && s.contains("填写方式") && s.contains("保存方式")
                                        && s.contains("量表来源") && s.contains("逐题快捷键") &&
                                        (choices?s.contains(QString("1～%1").arg(choices)):!s.contains("1～9"));
                                    if(qEnvironmentVariableIsSet("AD_CAPTURE"))help->grab().save(qEnvironmentVariable("AD_CAPTURE")+code+QString::number(pass)+"-help.png");
                                    button(*help,"我知道了")->click();
                                });
                                button(*popup,"帮助")->click();
                                expect(correct,"scale help text or shortcut range");
                                popup->activateWindow();
                                QApplication::processEvents();
                            }
                            auto jump=popup->findChild<QComboBox*>("stepJump");
                            expect(jump,"unified navigation");
                            auto original=popup->size();
                            popup->resize(360,325);
                            QApplication::processEvents();
                            for(auto name:{"上一题","清除本题","下一题",open->text().contains("医生") || (code=="SCD" && !pass)?"返回量表":"交回评估员"}){
                                auto action=button(*popup,name);
                                expect(popup->rect().contains(QRect(action->mapTo(popup,QPoint()),action->size())),"clipped footer");
                            }
                            popup->resize(original);
                            QApplication::processEvents();
                            if(jump){
                                expect(jump->count()>1,"empty guided sequence");
                                if(pass)expect(jump->count()==9,"SCD handoff");
                                if(code=="EHI")expect(jump->count()==10,"EHI pair count");
                                if(code=="GDS")expect(jump->count()==15,"GDS raw count");
                                if(code=="PSQI")expect(jump->count()==19,"PSQI self count");
                            }
                            auto choice=[&](QString value){
                                for(auto b:popup->findChildren<QPushButton*>())
                                    if(b->isVisible() && b->property("answer").toString()==value){b->click();return true;}
                                return false;
                            };
                            if(code=="EHI"){
                                expect(choice("1/1"),"EHI both hands");
                                button(*popup,"清除本题")->click();
                                expect(dialog->findChild<QLineEdit*>("F11.1.L")->text().isEmpty() &&
                                       dialog->findChild<QLineEdit*>("F11.1.R")->text().isEmpty(),"EHI clear pair");
                                expect(choice("2/0"),"EHI choice");
                                expect(dialog->findChild<QLineEdit*>("F11.1.L")->text()=="2" &&
                                       dialog->findChild<QLineEdit*>("F11.1.R")->text()=="0","EHI mapping");
                            }
                            if(code=="NPI"){
                                const int initial=jump->count();
                                jump->activated(jump->findText("1.present"));
                                auto present=popup->findChild<QLineEdit*>("1.present");
                                expect(present,"NPI first symptom");
                                present->setText("1");
                                expect(jump->count()==initial+4,"NPI expand four");
                                button(*popup,"下一题")->click();
                                auto frequency=popup->findChild<QLineEdit*>("1.frequency");
                                expect(frequency,"NPI frequency");
                                frequency->setText("2");
                                button(*popup,"上一题")->click();
                                present->setText("0");
                                expect(jump->count()==initial && !frequency->isEnabled(),"NPI collapse");
                            }
                            if(code=="ESS"){
                                button(*popup,"大字")->click();
                                QApplication::processEvents();
                                if(qEnvironmentVariableIsSet("AD_CAPTURE"))popup->grab().save(qEnvironmentVariable("AD_CAPTURE")+"large.png");
                                button(*popup,"大字")->click();
                                QElapsedTimer timer;
                                timer.start();
                                for(int n=0;n<8;++n){
                                    expect(choice(QString::number(n%4)),"ESS rating");
                                    if(n<7)button(*popup,"下一题")->click();
                                }
                                const auto clickTime=timer.nsecsElapsed();
                                int sum=0;
                                for(int n=1;n<=8;++n)sum+=dialog->findChild<QLineEdit*>(QString::number(n))->text().toInt();
                                expect(sum==12,"ESS transfer");
                                for(int n=0;n<7;++n)button(*popup,"上一题")->click();
                                for(int i=0;i<8;++i)dialog->findChild<QLineEdit*>(QString::number(i+1))->clear();
                                QApplication::processEvents();
                                timer.restart();
                                for(int n=0;n<8;++n){
                                    for(auto type:{QEvent::KeyPress,QEvent::KeyRelease}){
                                        QKeyEvent event(type,Qt::Key_1+n%4,Qt::AltModifier);
                                        QApplication::sendEvent(popup,&event);
                                    }
                                    expect(dialog->findChild<QLineEdit*>(QString::number(n+1))->text()==QString::number(n%4),"ESS keyboard transfer");
                                }
                                qInfo()<<"ESS mouse_ns"<<clickTime<<"keyboard_ns"<<timer.nsecsElapsed();
                                jump->activated(0);
                            }
                            if(code=="FAQ"){
                                expect(choice("0"),"FAQ zero");
                                button(*popup,"下一题")->click();
                                expect(choice("NA"),"FAQ NA");
                                expect(dialog->findChild<QLineEdit*>("1")->text()=="0" &&
                                       dialog->findChild<QLineEdit*>("2")->text()=="NA" &&
                                       dialog->findChild<QLineEdit*>("3")->text().isEmpty(),"FAQ zero NA blank");
                                button(*popup,"上一题")->click();
                            }
                            if(code=="GDS"){
                                expect(choice("1") && dialog->findChild<QComboBox*>("paper.gds15.q1")->currentData()=="1"
                                    && dialog->findChild<QLineEdit*>("1")->text().isEmpty(),"GDS scoring separation");
                            }
                            if(code=="SCDQ9" || pass)expect(choice("2"),"D group");
                            if(code=="RBDSQ")expect(choice("0"),"RBDSQ zero");
                            if(code=="ECOG")expect(choice("NA"),"ECOG NA");
                            if(code=="PSQI"){
                                auto line=popup->findChild<QLineEdit*>();
                                expect(line,"PSQI time");
                                line->setText("22:30");
                                expect(dialog->findChild<QLineEdit*>("1")->text()=="22:30","PSQI mapping");
                                button(*popup,"清除本题")->click();
                                expect(line->text().isEmpty() && dialog->findChild<QLineEdit*>("1")->text().isEmpty(),"PSQI clear");
                                line->setText("22:30");
                            }
                            QApplication::processEvents();
                            for(auto b:popup->findChildren<QPushButton*>()){
                                if(!b->isVisible() || !b->property("answer").isValid())continue;
                                auto label=b->findChild<QLabel*>();
                                expect(label && label->isVisible() && !label->text().isEmpty(),"answer label missing");
                                expect((label->palette().color(QPalette::WindowText).lightness()>180)==b->isChecked(),"answer contrast");
                            }
                            if(qEnvironmentVariableIsSet("AD_CAPTURE"))
                                popup->grab().save(qEnvironmentVariable("AD_CAPTURE")+code+QString::number(pass)+"-guided.png");
                            button(*popup,"下一题")->click();
                            button(*popup,"上一题")->click();
                            if(jump){
                                const auto total=jump->count();
                                for(int n=0;n<total;++n){
                                    jump->activated(n);
                                    expect(jump->currentIndex()==n,"question navigation");
                                }
                                qInfo()<<"Guided targets"<<code<<pass<<total;
                            }
                            visited=true;
                            popup->close();
                        });
                        if(open->menu())open->menu()->actions().at(pass)->trigger();
                        else open->click();
                        expect(visited,"guided popup not opened");
                    }
                }
                if (!submit && code=="MOCAB")
                {
                    dialog->resize(1320,820);
                    for (auto b:dialog->findChildren<QPushButton*>())
                        if (b->text()=="展开摘要") b->click();
                    button(*dialog->findChild<QLineEdit*>("1")->parentWidget(),"1")->click();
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
                if(code=="MOCAB"){
                    expect(button(*dialog,"正式提交")->objectName()=="primary","completed form restores primary action");
                    if(submit && qEnvironmentVariableIsSet("AD_UI_REVIEW")){
                        dialog->resize(1320,820);
                        for(auto b:dialog->findChildren<QPushButton*>())if(b->text()=="展开摘要")b->click();
                        QApplication::processEvents();
                        dialog->grab().save(qEnvironmentVariable("AD_UI_REVIEW")+"editor-complete.png");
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
    query.finish();
    Workflow reviewer({"reviewer",saved.first().hospitalId,true,true});
    reviewer.decide(flow.list({},id).first(),"approved","逐项核对");
    reviewer.decide(flow.list({},id).first(),"archived","");
    QStringList archiveIds;
    for(auto &r:flow.history(saved.first().patientId))if(r.task==id)archiveIds<<r.id;
    expect(archiveIds.size()==21,"incomplete archived task");
    expect(query.exec("SELECT count(*) FROM scale_response") && query.next() && query.value(0).toInt()==48,"21 archived response count");
    query.finish();
    if(qEnvironmentVariableIsSet("AD_CAPTURE")){
        auto dest=qEnvironmentVariable("AD_CAPTURE")+"archived21.sqlite";
        if(!QFileInfo::exists(dest))expect(Unified::exportDatabase(QSqlDatabase::database("adscale"),archiveIds,dest).isEmpty(),"archive export");
    }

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
    grab(&w,"workbench");
    auto queue=w.findChild<QTableWidget*>("workQueue");
    expect(queue && queue->columnCount()==7 && queue->horizontalHeader()->isSortIndicatorShown(),"work queue");
    button(w,"患者档案")->click();
    grab(&w,"patients");
    QTimer::singleShot(0,[&]{
        auto d=QApplication::activeModalWidget();
        auto l=d->findChild<QListWidget*>("scalePicker");
        auto all=button(*d,"全选"),clear=button(*d,"清空"),save=button(*d,"创建任务");
        expect(!save->isEnabled() && !clear->isEnabled(),"empty picker");
        all->click();
        for(int i=0;i<l->count();++i)expect(l->item(i)->checkState()==Qt::Checked,"select all");
        expect(!all->isEnabled() && save->isEnabled(),"full picker");
        l->item(0)->setCheckState(Qt::Unchecked);
        expect(all->isEnabled() && clear->isEnabled(),"partial picker");
        clear->click();
        for(int i=0;i<l->count();++i)expect(l->item(i)->checkState()==Qt::Unchecked,"clear all");
        expect(!save->isEnabled(),"empty submission");
        for(int i=0;i<l->count();++i)if(i==0 || i==3)l->item(i)->setCheckState(Qt::Checked);
        grab(d,"create");button(*d,"创建任务")->click();
    });
    button(w,"创建评估任务")->click();
    expect(flow.list().size()==2,"create UI");
    auto phase=w.findChild<QComboBox*>("taskPhase");
    expect(phase,"task views");phase->setCurrentText("草稿管理");grab(&w,"drafts");
    bool autosaved=false;
    QTimer::singleShot(100,[&]{
        auto d=qobject_cast<QDialog*>(QApplication::activeModalWidget());
        d->resize(1320,820);
        for(auto b:d->findChildren<QPushButton*>())if(b->text()=="展开摘要")b->click();
        QTimer::singleShot(0,d,[&]{
            auto popup=QApplication::activeModalWidget();
            auto jump=popup->findChild<QComboBox*>("stepJump");
            expect(jump,"missing guided task picker");
            jump->activated(jump->findText("3-2"));
            auto field=popup->findChild<QLineEdit*>("3-2");
            expect(field,"missing guided task field");
            field->setText("2");
            QTimer::singleShot(2400,popup,[&,popup]{
                auto draft=flow.list({},key).first().items.first();
                autosaved=draft.input.answers["3-2"]==2;
                popup->close();
            });
        });
        d->findChild<QPushButton*>("guidedEntry")->click();
        expect(d->findChild<QLineEdit*>("3-2")->text()=="2","task control not restored");
        expect(button(*d,"完成本表")->isEnabled() && button(*d,"完成本表")->objectName()=="checkForm",
               "incomplete form keeps validation available as a secondary action");
        grab(d,"editor");
        if(qEnvironmentVariableIsSet("AD_UI_REVIEW")){
            d->resize(1080,720);
            for(auto b:d->findChildren<QPushButton*>())if(b->text()=="收起摘要")b->click();
            grab(d,"editor-compact");
        }
        d->reject();
    });
    button(*w.findChild<QStackedWidget*>("workspacePages")->currentWidget(),"继续填写")->click();expect(autosaved,"autosave failed");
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
    button(*w.findChild<QStackedWidget*>("workspacePages")->currentWidget(),"继续填写")->click();expect(switched,"switch failed");
    t=flow.list({},key).first();
    t.items[0].input.answers=completeAnswers();
    flow.save(key,t.items[0],true);
    flow.submit(t);
    reject([&]{flow.submit(t);});reject([&]{flow.save(key,t.items[0],false);});
    QSqlQuery check(QSqlDatabase::database("adscale"));
    expect(check.exec("SELECT count(*) FROM scale_response") && check.next() && !check.value(0).toInt(),"early publication");
    expect(!check.exec("DELETE FROM audit_events"),"audit delete");
    button(w,"我的工作")->click();
    auto workspace=w.findChild<QStackedWidget*>("workspacePages");
    auto current=workspace->currentWidget();
    auto work=current->findChild<QTableWidget*>("workQueue");
    for(auto b:current->findChildren<QPushButton*>())if(b->text().startsWith("全部待办"))b->click();
    work->sortItems(5,Qt::AscendingOrder);
    expect(work->rowCount()==2,"all tasks after sort");
    grab(&w,"sorted");
    const auto target=work->item(0,0)->data(Qt::UserRole+1).toString();
    expect(!work->item(0,6)->text().isEmpty() && !work->isRowHidden(0),"visible queue action");
    work->cellClicked(0,1);
    expect(workspace->currentWidget()==current,"patient data cells do not navigate");
    for(int row=0;row<work->rowCount();++row){
        expect(work->item(row,5)->flags()==Qt::NoItemFlags,"status badge is read-only");
        work->cellClicked(row,5);
        expect(workspace->currentWidget()==current && !QApplication::activePopupWidget(),"status has no action");
    }
    work->cellClicked(0,6);
    if(target!=key){
        auto taskList=w.findChild<QTableWidget*>("taskList");
        expect(taskList->currentItem() && taskList->currentItem()->data(Qt::UserRole).toString()==target,"sorted task identity");
    }else expect(workspace->currentWidget()->findChild<QPlainTextEdit*>(),"review route");
    button(w,"评估任务")->click();grab(&w,"tasks");
    auto taskRows=w.findChild<QTableWidget*>("taskList");
    expect(taskRows->rowCount()==2 && taskRows->item(0,2)->data(Qt::UserRole+3)!=taskRows->item(1,2)->data(Qt::UserRole+3),
           "same-day tasks have distinct visible identifiers");
    button(w,"量表目录")->click();grab(&w,"catalog");
    button(w,"查询与统计")->click();grab(&w,"search");
    auto pairId=flow.create(id,"自定义评估",QDate::currentDate(),{"SCD","SCDQ9","HAMD17"});
    auto pair=flow.list({},pairId).first();
    auto &base=pair.items[0],&shortForm=pair.items[1],&ham=pair.items[2];
    for(int i=1;i<=9;++i)base.input.answers["D0"+QString::number(i)]="1";
    for(int i=1;i<=17;++i)base.input.answers["F9."+QString::number(i)]=0;
    base.input.answers["D_SCORE"]=9;
    flow.save(pairId,base,false);
    expect(Workflow::preview(base.input,shortForm.input).patch.size()==9,"nine matches");
    shortForm.input.answers={{"D01","2"},{"D02",QJsonObject{{"answer_state","refused"}}}};
    flow.save(pairId,shortForm,false);
    auto patch=Workflow::preview(base.input,shortForm.input).patch;
    expect(patch.size()==7 && !patch.contains("D01") && !patch.contains("D02"),"preserve answers");
    reject([&]{flow.reuse(pairId,shortForm,"SCD",0,patch);});
    reject([&]{flow.reuse(key,shortForm,"SCD",base.rev,patch);});
    reject([&]{other.reuse(pairId,shortForm,"SCD",base.rev,patch);});
    QTimer::singleShot(0,[&]{
        auto editor=qobject_cast<QDialog*>(QApplication::activeModalWidget());
        auto reuse=editor->findChild<QPushButton*>("reuseSCD");
        expect(reuse,"missing reuse");
        QTimer::singleShot(0,[]{button(*QApplication::activeModalWidget(),"独立填写")->click();});
        reuse->click();
        expect(!shortForm.input.answers.contains("D03"),"cancel copied answers");
        QTimer::singleShot(0,[]{button(*QApplication::activeModalWidget(),"确认复用")->click();});
        reuse->click();
        QTimer::singleShot(0,[]{
            auto reopened=qobject_cast<QDialog*>(QApplication::activeModalWidget());
            expect(reopened && reopened->findChild<QComboBox*>("D03")->currentData()=="1","reuse display");
            reopened->reject();
        });
    });
    editTask(&w,records,flow,pair,"SCDQ9");
    expect(flow.list({},pairId).first().items[1].input.answers["D03"]=="1","saved reuse");
    patch=Workflow::preview(base.input,ham.input).patch;
    expect(patch.size()==17 && patch["F9.1"]==0,"zero score");
    flow.reuse(pairId,ham,"SCD",base.rev,patch);
    base.input.answers={};
    expect(Workflow::preview(ham.input,base.input).patch.size()==17,"reverse");
    base.input.assessmentDate=QDate::currentDate().addDays(-1);
    expect(Workflow::preview(ham.input,base.input).patch.isEmpty(),"date mismatch");

}

void testClinical(RecordService &records){
    auto p=require(records.savePatient({{},"DEMO-H001","001","模拟患者丙",Sex::Female,QDate(1960,1,1)}));
    Workflow user({"local",p.hospitalId,true}),doctor({"doctor",p.hospitalId,true,true});
    Workflow self({"local",p.hospitalId,true,true}),outside({"doctor","DEMO-H002",true,true});
    auto refuse=[](auto f){try{f();}catch(const QString&){return;}throw std::runtime_error("expected rejection");};
    auto day=QDate::currentDate().addDays(-60);
    auto key=user.create(p.patientId,"首次评估",day,{"MOCAB","ESS"});
    auto get=[&]{return user.list({},key).first();};
    auto t=get();
    t.items[0].input.answers=completeAnswers();
    for(int n=1;n<=8;++n)t.items[1].input.answers[QString::number(n)]=0;
    for(auto &a:t.items)user.save(key,a,true);
    user.submit(t,"初次备注","条件 A");
    auto pending=get();
    refuse([&]{user.decide(pending,"approved","意见");});
    refuse([&]{self.decide(pending,"approved","意见");});
    refuse([&]{outside.decide(pending,"approved","意见");});
    refuse([&]{doctor.decide(pending,"archived","");});
    refuse([&]{doctor.decide(pending,"returned","","ESS");});
    doctor.decide(pending,"returned","复核分项","ESS");
    t=get();
    refuse([&]{user.save(key,t.items[0],true);});
    user.save(key,t.items[1],true);
    refuse([&]{user.submit(t);});
    user.submit(t,"复核后备注","条件 A","原答核对无误");
    refuse([&]{doctor.decide(pending,"approved","过期");});
    doctor.decide(get(),"approved","核对完成");
    auto count=[](QString table){
        QSqlQuery q(QSqlDatabase::database("adscale"));
        if(!q.exec("SELECT count(*) FROM "+table) || !q.next())throw QString("查询失败");
        return q.value(0).toInt();
    };
    expect(!count("scale_response") && !count("assessments"),"published before archive");
    QSqlQuery q(QSqlDatabase::database("adscale"));
    expect(q.exec("CREATE TEMP TRIGGER fail_second BEFORE INSERT ON scale_response WHEN NEW.scale_code='ess' BEGIN SELECT RAISE(ABORT,'failure'); END"),"inject");
    refuse([&]{doctor.decide(get(),"archived","");});
    expect(get().state=="approved" && !count("assessments") && !count("scale_response") && !count("archived_forms"),"partial archive");
    q.exec("DROP TRIGGER fail_second");
    auto approved=get();doctor.decide(approved,"archived","");
    refuse([&]{doctor.decide(approved,"archived","");});
    expect(get().state=="archived" && count("assessments")==2 && count("scale_response")==2,"archive");
    auto old=user.history(p.patientId);
    auto original=Clinical::document(old,1);
    expect(original.contains("复核后备注") && original.contains("核对完成"),"report metadata");
    t=get();
    expect(!records.saveAssessment(t.items.first().input,SaveMode::Submit).ok(),"bypassed archive");
    refuse([&]{user.save(key,t.items.first(),false);});
    doctor.decide(get(),"correction","更正原始抄录","ESS");
    t=get();t.items[1].input.answers["1"]=2;
    user.save(key,t.items[1],true);user.submit(t,"更正备注","条件 A","按原表修正");
    expect(Clinical::document(user.history(p.patientId),1)==original,"previous effective changed");
    doctor.decide(get(),"approved","更正已核对");doctor.decide(get(),"archived","");
    expect(count("scale_response")==2 && count("archived_forms")==4,"duplicate public answers");
    expect(!q.exec("DELETE FROM archived_forms"),"archive mutable");
    expect(q.exec("SELECT revision FROM scale_response WHERE scale_code='ess'") && q.next() && q.value(0)==2,"public revision");
    q.finish();
    auto plan=user.plan(key,QDate::currentDate().addDays(-3),"评估员甲","预约");
    refuse([&]{user.plan(key,QDate::currentDate().addDays(-3),"评估员甲","重复");});
    user.revisePlan(plan,QDate::currentDate(),"改期",false);
    auto next=user.arrive(plan);
    refuse([&]{user.arrive(plan);});
    auto cancelled=user.plan(key,QDate::currentDate().addDays(30),"甲","复查");
    user.revisePlan(cancelled,{},"取消",true);
    refuse([&]{user.arrive(cancelled);});
    auto follow=user.list({},next).first();
    expect(follow.patient==p.patientId && follow.items.size()==2,"follow-up lost context");
    for(int n=0;n<2;++n){
        follow.items[n].input.answers=t.items[n].input.answers;
        user.save(next,follow.items[n],true);
    }
    user.submit(follow,"定期复测","条件 A");
    doctor.decide(user.list({},next).first(),"approved","通过");
    doctor.decide(user.list({},next).first(),"archived","");
    require(records.savePatient({p.patientId,p.hospitalId,p.localPatientNo,"更新姓名",p.sex,p.birthDate}));
    QSqlDatabase::database("adscale").close();expect(initializeDatabase(),"restart");
    auto full=user.history(p.patientId,true);
    QList<History> previous,compare;
    for(auto &r:full)if(r.task==key && r.edition==1)previous<<r;
    expect(Clinical::document(previous,1)==original,"original document lost");
    for(auto &r:user.history(p.patientId))if(r.code=="ESS")compare<<r;
    expect(compare.size()==2 && Clinical::comparable(compare[0],compare[1]),"comparable");
    auto changed=compare[0];changed.condition.clear();
    expect(!Clinical::comparable(changed,compare[1]),"unknown condition");
    changed=compare[0];changed.version="2.0";
    expect(!Clinical::comparable(changed,compare[1]),"different version");
    expect(outside.history().isEmpty() && outside.plans().isEmpty(),"site isolation");
    QTemporaryDir dir;
    for(int type=0;type<3;++type){
        auto html=Clinical::document(type==0?compare.mid(0,1):type==1?previous:compare,type);
        if(type==2)expect(html.contains("差值"),"comparison missing differences");
        auto path=dir.filePath("report.pdf");
        if(qEnvironmentVariableIsSet("AD_CAPTURE"))path=qEnvironmentVariable("AD_CAPTURE")+QString("report-%1.pdf").arg(type);
        expect(Clinical::pdfFile(html,path) && QFileInfo(path).size()>2000,"pdf write");
    }
    if(qEnvironmentVariableIsSet("AD_CAPTURE")){
        QStringList ids;
        for(auto &r:user.history(p.patientId))ids<<r.id;
        auto dest=qEnvironmentVariable("AD_CAPTURE")+"clinical.sqlite";
        if(!QFileInfo::exists(dest))expect(Unified::exportDatabase(QSqlDatabase::database("adscale"),ids,dest).isEmpty(),"clinical export");
    }
    MainWindow w(nullptr,&records,false);w.resize(1320,800);w.show();
    auto pages=w.findChild<QStackedWidget*>("workspacePages");
    button(w,"随访计划")->click();
    for(auto box:pages->currentWidget()->findChildren<QComboBox*>())
        if(box->findText("已取消")>=0)box->setCurrentText("已取消");
    for(const auto &outcome:QStringList{"到诊","取消"}){
        button(w,"患者档案")->click();
        auto patients=pages->currentWidget()->findChild<QTableWidget*>("patientTable");
        for(int i=0;i<patients->rowCount();++i)if(patients->item(i,1)->text()==p.name)patients->selectRow(i);
        auto timeline=pages->currentWidget()->findChild<QListWidget*>();
        auto hits=timeline->findItems("随访 · "+outcome,Qt::MatchContains);
        expect(hits.size()==1,"unique follow-up timeline event");
        const auto due=hits.first()->text().left(10);
        timeline->itemActivated(hits.first());
        auto plans=pages->currentWidget()->findChild<QTableWidget*>();
        const int row=plans->currentRow();
        expect(row>=0 && !plans->isRowHidden(row) && plans->item(row,1)->text()==due &&
               plans->item(row,3)->text()==outcome,"timeline opens exact visit despite previous filter");
    }
    for(auto page:{"我的工作","审核中心","随访计划","患者档案","历史评估","趋势分析","评估报告"}){
        button(w,page)->click();QApplication::processEvents();
        if(QString(page)=="历史评估"){
            auto history=pages->currentWidget();
            auto table=history->findChild<QTableWidget*>();
            table->clearSelection();
            expect(!button(*history,"趋势分析")->isEnabled() && !button(*history,"评估报告")->isEnabled(),
                   "no report action after deselection");
            table->selectRow(0);
            expect(button(*history,"评估报告")->isEnabled(),"report action restored");
        }
    }
    auto doc=w.findChild<QTextBrowser*>("clinicalDoc");
    expect(doc && doc->toPlainText().contains("模拟患者丙"),"report page");
    auto taskId=user.create(p.patientId,"自定义评估",QDate::currentDate(),{"MOCAB"});
    auto latest=user.list({},taskId).first();latest.items.first().input.answers=completeAnswers();
    user.save(taskId,latest.items.first(),true);user.submit(latest,"待复核");
    button(w,"审核中心")->click();
    auto stack=w.findChild<QStackedWidget*>("workspacePages");
    auto screen=stack->currentWidget();
    auto grid=screen->findChild<QTableWidget*>();
    grid->clearSelection();
    expect(!button(*screen,"审核记录")->isEnabled() && !button(*screen,"整组审核通过")->isVisible(),
           "clearing review selection hides actions");
    for(int i=0;i<grid->rowCount();++i)if(grid->item(i,3)->text()=="待审核")grid->selectRow(i);
    auto assumeRole=[](QWidget *screen){
        for(auto combo:screen->findChildren<QComboBox*>())if(combo->findText("审核医生 · 本地演示")>=0)combo->setCurrentIndex(1);
    };
    assumeRole(screen);
    for(auto note:screen->findChildren<QPlainTextEdit*>())if(!note->isReadOnly())note->setPlainText("按纸表核对");
    button(*screen,"整组审核通过")->click();
    expect(user.list({},taskId).first().state=="approved","review UI");
    screen=stack->currentWidget();assumeRole(screen);
    QTimer::singleShot(100,[]{auto m=qobject_cast<QMessageBox*>(QApplication::activeModalWidget());if(m)m->button(QMessageBox::Yes)->click();});
    button(*screen,"正式归档")->click();
    expect(user.list({},taskId).first().state=="archived","archive UI");
    button(*stack->currentWidget(),"查看归档报告")->click();
    expect(stack->currentWidget()->findChild<QTextBrowser*>()->toPlainText().contains("按纸表核对"),"archive report context");
    QTimer::singleShot(500,[]{if(auto d=qobject_cast<QDialog*>(QApplication::activeModalWidget()))d->reject();});
    button(*stack->currentWidget(),"打印预览")->click();
}
int main(int argc, char* argv[])
{
    qputenv("QT_FORCE_STDERR_LOGGING", "1");
    QApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
    QApplication app(argc, argv);
    if(qEnvironmentVariableIsSet("AD_UI_REVIEW"))app.setStyleSheet(workstationTheme());
    if (qEnvironmentVariableIsSet("AD_CAPTURE") || qEnvironmentVariableIsSet("AD_UI_REVIEW")) {
        QFontDatabase::addApplicationFont("C:/Windows/Fonts/msyh.ttc");
        QFontDatabase::addApplicationFont("C:/Windows/Fonts/msyhbd.ttc");
    }
    try {
        if(app.arguments().contains("--trial-isolation")){
            QTemporaryDir root;
            expect(root.isValid(),"trial test directory");
            const auto source=root.filePath("clinic-demo-v3");
            const auto db=source+"/ad-scale.db";
            qputenv("AD_SCALE_DATA_DIR",root.filePath("must-not-exist").toUtf8());
            QString previous;
            {
                TrialSession trial;
                trial.open(source);
                previous=trial.path();
                expect(!QFileInfo::exists(source),"created persistent demo");
                auto q=Access::run("SELECT count(*) FROM tasks");
                expect(q.next() && q.value(0).toInt()==600,"temporary seed");
                q.finish();
                QSqlDatabase::database("adscale").close();
                expect(QDir().mkpath(source) && QFile::copy(previous+"/ad-scale.db",db),"fixture");
            }
            expect(!QFileInfo::exists(previous),"seed cleanup");
            QFile mark(source+"/fixture-v1");
            expect(mark.open(QIODevice::WriteOnly) && mark.write("AD-course-1")==11,"marker");
            mark.close();
            auto bytes=[&]{
                QFile f(db);
                expect(f.open(QIODevice::ReadOnly),"read fixture");
                return f.readAll();
            };
            const auto before=bytes();
            for(int i=0;i<2;++i){
                {
                    TrialSession trial;
                    trial.open(source);
                    previous=trial.path();
                    expect(QSqlDatabase::database("adscale").databaseName()==previous+"/ad-scale.db","unexpected path");
                    auto q=Access::run("SELECT count(*) FROM accounts WHERE login='entry1' AND enabled=1");
                    expect(q.next() && q.value(0).toInt()==1,"previous changes leaked");
                    q.finish();
                    expect(Access::run("UPDATE accounts SET enabled=0 WHERE login='entry1'").numRowsAffected()==1,"trial write");
                }
                expect(!QFileInfo::exists(previous) && bytes()==before,"snapshot cleanup or source changed");
            }
            QFile journal(db+"-journal");
            expect(journal.open(QIODevice::WriteOnly),"journal fixture");
            journal.close();
            for(int i=0;i<2;++i){
                bool stopped=false;
                try { TrialSession trial; previous=trial.path(); trial.open(source); }
                catch(const QString &){stopped=true;}
                expect(stopped && !QFileInfo::exists(previous),"unsafe snapshot accepted");
                if(!i)expect(journal.remove() && mark.remove(),"remove test marker");
            }
            expect(!QFileInfo::exists(root.filePath("must-not-exist")) && bytes()==before,"persistent write");
            return 0;
        }
        if(app.arguments().contains("--upgrade-fixture")){
            QTemporaryDir db;
            expect(db.isValid() && QFile::copy(app.arguments().last(),db.filePath("ad-scale.db")),"fixture copy");
            expect(initializeDatabase(db.path()) && initializeDatabase(db.path()),"upgrade phase 1");
            auto connection=QSqlDatabase::database("adscale");
            auto backups=QDir(db.path()).entryList({"*.bak"});expect(backups.size()==1,"one backup");
            QSqlQuery q(connection);
            q.prepare("ATTACH DATABASE ? AS old");q.addBindValue(db.filePath(backups.first()));
            expect(q.exec(),"attach backup");
            QStringList tables{"patients","assessments","tasks","task_items","visits","scale_response","scale_result","unified_history","audit_events"};
            for(auto extra:{"review_events","archived_forms","followups","task_templates","assessment_response_map"}){
                expect(q.exec("SELECT 1 FROM old.sqlite_master WHERE type='table' AND name='"+QString(extra)+"'"),"backup schema");
                if(q.next())tables<<extra;
            }
            for(auto table:tables){
                QString name=table;
                for(auto prefix:{"main.","old."}){
                    auto other=QString(prefix)=="main."?"old.":"main.";
                    expect(q.exec("SELECT * FROM "+QString(prefix)+name+" EXCEPT SELECT * FROM "+other+name) && !q.next(),"old data changed");
                }
            }
            expect(q.exec("PRAGMA foreign_key_check") && !q.next(),"foreign key");
            q.finish();connection.close();
            qInfo()<<"PASS: upgrade, backup and repeat, identical tables"<<tables.size();return 0;
        }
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
            for(auto table:{"review_events","archived_forms","followups","workflow_version","task_items","tasks","visits","task_templates"})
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
        const auto closeTestDatabase=qScopeGuard([]{
            if(QSqlDatabase::contains("adscale"))QSqlDatabase::database("adscale",false).close();
        });
        qputenv("AD_SCALE_DATA_DIR", QDir::current().relativeFilePath(database.path()).toUtf8());
        expect(initializeDatabase() && seedDemoHospitals(), "database/fixture initialization failed");
        RecordService records;
        if(app.arguments().contains("--access")){
            Research::testAccess(records);
            auto loginExample=[&](QString preset,int site){
                QTimer::singleShot(0,&app,[&]{
                    auto d=app.activeModalWidget();
                    auto pick=d->findChild<QComboBox*>("demoSite");
                    pick->setCurrentIndex(site-1);
                    d->findChild<QPushButton*>("preset_"+preset)->click();
                    if(qEnvironmentVariableIsSet("AD_CAPTURE"))d->grab().save(qEnvironmentVariable("AD_CAPTURE")+"login-"+preset+".png");
                    d->findChild<QPushButton*>("signIn")->click();
                });
                expect(Research::authenticate(true,true),"login dialog");
                expect(Access::login==preset+QString::number(site),"example identity");
            };
            loginExample("entry",2);
            {
                MainWindow w(nullptr,&records,false);w.resize(1320,800);w.show();
                auto workspace=w.findChild<QStackedWidget*>("workspacePages");
                auto current=[&]{return workspace->currentWidget();};
                auto dataScope=[&]{return current()->findChild<QComboBox*>("demoDataScope");};
                auto queue=[&]{return current()->findChild<QTableWidget*>("workQueue");};
                auto visibleRows=[](QTableWidget *table){
                    int visible=0;
                    for(int row=0;row<table->rowCount();++row)if(!table->isRowHidden(row))++visible;
                    return visible;
                };
                auto originalQueue=queue();
                expect(!w.findChild<QPushButton*>("site")->isVisible() &&
                       w.findChild<QLabel*>("siteLabel")->text()=="澄川康复医院","single hospital is plain text");
                bool pickerOpened=false;
                QTimer::singleShot(0,[&]{
                    auto d=qobject_cast<QDialog*>(app.activeModalWidget());if(!d)return;
                    auto query=d->findChild<QLineEdit*>();auto grid=d->findChild<QTableWidget*>();
                    if(query && grid){
                        query->setText("0004");
                        pickerOpened=visibleRows(grid)==1 && !button(*d,"下一步")->isEnabled();
                    }
                    d->reject();
                });
                button(*current(),"＋ 新建评估")->click();
                expect(pickerOpened && queue()==originalQueue,"assessment patient picker and cancel");
                expect(dataScope()->currentIndex()==0 && visibleRows(originalQueue)==5,"five workbench cases");
                dataScope()->setCurrentIndex(1);
                auto allQueue=queue();
                expect(allQueue==originalQueue && allQueue->rowCount()==120,"full workbench data without recreating view");
                dataScope()->setCurrentIndex(0);
                bool opened=false;
                for(int i=0;i<originalQueue->rowCount();++i)if(!originalQueue->isRowHidden(i) && originalQueue->item(i,5)->text()=="退回修改"){
                    originalQueue->cellClicked(i,6);
                    QTimer::singleShot(100,[&]{
                        auto d=qobject_cast<QDialog*>(app.activeModalWidget());if(!d)return;
                        for(auto text:d->findChildren<QPlainTextEdit*>())if(text->toPlainText().contains("退回原因"))opened=true;
                        d->reject();
                    });
                    QApplication::processEvents();break;
                }
                expect(opened,"returned scale direct edit and reason");
                button(*current(),"返回我的工作")->click();
                button(w,"患者档案")->click();
                auto patientGrid=current()->findChild<QTableWidget*>("patientTable");
                patientGrid->clearSelection();
                expect(!button(w,"编辑资料")->isEnabled() && !button(w,"创建评估任务")->isEnabled(),
                       "cleared selection cannot edit a patient");
                auto searchPatient=current()->findChild<QLineEdit*>();
                searchPatient->setText("不存在的患者");
                expect(!button(w,"创建评估任务")->isEnabled() && !button(w,"历史评估")->isEnabled(),"no actions without patient");
                searchPatient->clear();
                expect(button(w,"创建评估任务")->isEnabled(),"actions restored");
                expect(patientGrid->rowCount()==5,"five patient examples");
                dataScope()->setCurrentIndex(1);
                expect(patientGrid->rowCount()==40,"full patient data");
                dataScope()->setCurrentIndex(0);
                button(w,"评估任务")->click();
                auto taskGrid=current()->findChild<QTableWidget*>("taskList");
                expect(taskGrid->rowCount()==5,"five task examples");
                auto phase=current()->findChild<QComboBox*>("taskPhase");
                auto search=current()->findChild<QLineEdit*>();
                search->setText("0004");phase->setCurrentText("退回修改");
                button(w,"量表目录")->click();button(w,"返回评估任务")->click();
                expect(search->text()=="0004" && phase->currentText()=="退回修改" && taskGrid->rowCount()==1,"return retains filters");
                search->clear();phase->setCurrentIndex(0);
                dataScope()->setCurrentIndex(1);
                expect(taskGrid->rowCount()==120,"full task data");
                if(qEnvironmentVariableIsSet("AD_UI_REVIEW")){
                    QApplication::processEvents();
                    expect(taskGrid->visualItemRect(taskGrid->currentItem()).intersects(taskGrid->viewport()->rect()),"selected task in view");
                    expect(w.grab().save(qEnvironmentVariable("AD_UI_REVIEW")+"tasks-full.png"),"full task screenshot");
                }
                dataScope()->setCurrentIndex(0);
                button(w,"我的工作")->click();
                QTimer::singleShot(0,&w,[&]{
                    if(qEnvironmentVariableIsSet("AD_CAPTURE"))w.grab().save(qEnvironmentVariable("AD_CAPTURE")+"account.png");
                    QTimer::singleShot(0,&w,[&]{
                        auto prompt=qobject_cast<QMessageBox*>(app.activeModalWidget());
                        if(qEnvironmentVariableIsSet("AD_CAPTURE"))prompt->grab().save(qEnvironmentVariable("AD_CAPTURE")+"logout.png");
                        prompt->button(QMessageBox::Yes)->click();
                    });
                    w.findChild<QAction*>("logout")->trigger();
                });
                expect(app.exec()==42 && Access::login.isEmpty() && Access::sites().isEmpty(),"logout isolation");
            }
            loginExample("review",2);
            expect(Access::role()=="审核医生" && !Access::edit(),"review after logout");
            auto verifyHome=[&](QString title){
                if(qEnvironmentVariableIsSet("AD_CAPTURE"))app.setStyleSheet(workstationTheme());
                MainWindow w(nullptr,&records,false);w.resize(1120,800);w.show();
                auto current=w.findChild<QStackedWidget*>("workspacePages")->currentWidget();
                auto heading=current->findChild<QLabel*>("heading");
                expect(heading && heading->text()==title,"role landing");
                auto siteSwitch=w.findChild<QPushButton*>("site");
                expect(siteSwitch && !siteSwitch->isVisible() && w.findChild<QLabel*>("siteLabel")->isVisible(),"no misleading global scope switch");
                if(title=="审核中心"){
                    expect(current->findChildren<QTableWidget*>().size()==2,"review queue and scores");
                    auto scores=current->findChild<QTableWidget*>("reviewScores");
                    auto note=current->findChild<QPlainTextEdit*>("reviewNote");
                    auto find=current->findChild<QLineEdit*>("reviewSearch");
                    find->setText("0003");
                    expect(scores && scores->rowCount()>=2 && note,"pending scales");
                    note->setPlainText("第一表意见");scores->setCurrentCell(1,0);note->setPlainText("第二表意见");
                    auto pass=button(*current,"整组审核通过");
                    for(bool accept:{false,true}){
                        bool preview=false;
                        QTimer::singleShot(0,[&]{
                            auto d=qobject_cast<QDialog*>(QApplication::activeModalWidget());if(!d)return;
                            auto body=d->findChild<QPlainTextEdit*>();
                            preview=body && body->toPlainText().contains("第一表意见") && body->toPlainText().contains("第二表意见");
                            if(accept && preview)d->accept();else d->reject();
                        });
                        pass->click();expect(preview,"multi-scale review preview");
                    }
                    auto event=Access::run("SELECT note FROM review_events WHERE actor='review2' AND event='approved' ORDER BY seq DESC LIMIT 1");
                    expect(event.next() && event.value(0).toString().contains("第一表意见") && event.value(0).toString().contains("第二表意见"),"all opinions saved");
                    auto after=w.findChild<QStackedWidget*>("workspacePages")->currentWidget();
                    expect(after->findChild<QLineEdit*>("reviewSearch")->text()=="0003","review search restored");
                }else if(title=="数据概览"){
                    auto table=current->findChild<QTableWidget*>();
                    expect(table && table->rowCount()==Access::sites().size(),"authorized overview");
                    expect(!current->findChild<QComboBox*>("overviewScope")->isVisible(),"no redundant single site research filter");
                    button(w,"数据探索")->click();
                    auto explore=w.findChild<QStackedWidget*>("workspacePages")->currentWidget();
                    auto download=button(*explore,"导出当前结果");
                    auto scales=explore->findChildren<QListWidget*>();
                    expect(scales.size()==2 && download->isEnabled(),"research export ready");
                    for(auto list:scales)if(list->accessibleName()=="量表"){
                        for(int i=0;i<list->count();++i)list->item(i)->setCheckState(list->item(i)->text()=="FAQ"?Qt::Checked:Qt::Unchecked);
                    }
                    expect(!download->isEnabled(),"filter invalidates export");
                    button(*explore,"查询")->click();
                    button(w,"数据概览")->click();button(w,"数据探索")->click();
                    explore=w.findChild<QStackedWidget*>("workspacePages")->currentWidget();
                    download=button(*explore,"导出当前结果");
                    bool scoped=false;
                    QTimer::singleShot(0,[&]{
                        auto dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget());
                        if(!dialog)return;
                        for(auto label:dialog->findChildren<QLabel*>())if(label->text().contains("量表  FAQ") && label->text().contains("1 套量表"))scoped=true;
                        dialog->reject();
                    });
                    download->click();expect(scoped,"export keeps applied scope");
                }else{
                    auto tabs=current->findChild<QTabBar*>();
                    auto users=current->findChild<QTableWidget*>();
                    expect(tabs && users && users->rowCount()>0,"account management");
                    QLineEdit *navSearch=nullptr;
                    for(auto e:w.findChildren<QLineEdit*>())if(e->placeholderText()=="查找功能")navSearch=e;
                    QPushButton *group=nullptr;
                    for(auto b:w.findChildren<QPushButton*>())if(b->property("section").toString()=="组织管理")group=b;
                    expect(navSearch && group,"navigation search and group");
                    navSearch->show();navSearch->setText("医院与科室");
                    auto hospitals=button(w,"医院与科室");
                    expect(hospitals->isVisible(),"search expands matching group");
                    group->click();expect(!hospitals->isVisible(),"collapse filtered group");
                    group->click();expect(hospitals->isVisible(),"reopen filtered group");
                    navSearch->setText("无此功能");
                    expect(!hospitals->isVisible(),"unmatched navigation search hides links");
                    navSearch->clear();navSearch->hide();
                    tabs->setCurrentIndex(1);
                    expect(!users->isColumnHidden(6),"grants visible");
                    tabs->setCurrentIndex(0);
                    expect(users->isColumnHidden(6),"user list restored");
                    button(w,"患者档案")->click();
                    auto workspace=w.findChild<QStackedWidget*>("workspacePages");
                    auto grid=workspace->currentWidget()->findChild<QTableWidget*>("patientTable");
                    expect(grid && siteSwitch->isVisible() && grid->rowCount()>0,"admin can switch hospitals on clinical pages");
                    bool switched=false;
                    QTimer::singleShot(0,[&]{
                        auto menu=siteSwitch->menu();
                        for(auto a:menu->actions())if(a->data().toString()=="SIM-2" && a->isEnabled()){
                            switched=true;a->trigger();break;
                        }
                        menu->close();
                    });
                    siteSwitch->showMenu();
                    app.processEvents();
                    expect(switched,"SIM-2 menu action triggered");
                    expect(siteSwitch->text().contains("澄川"),"hospital caption updated");
                    expect(workspace->currentWidget()->findChild<QTableWidget*>("patientTable")==grid && grid->rowCount()>0,"hospital switch keeps patient page");
                    for(int i=0;i<grid->rowCount();++i){
                        auto p=records.getPatient(grid->item(i,0)->data(Qt::UserRole).toString());
                        expect(p.ok() && p.data->hospitalId=="SIM-2","switched patient hospital");
                    }
                    button(w,"我的工作")->click();
                    auto queue=workspace->currentWidget()->findChild<QTableWidget*>("workQueue");
                    expect(queue && queue->rowCount()>0,"switched work queue loaded");
                    auto visit=Access::run("SELECT v.site FROM visits v JOIN tasks t ON t.visit=v.id WHERE t.id=?",{queue->item(0,0)->data(Qt::UserRole+1)});
                    expect(visit.next() && visit.value(0)=="SIM-2","hospital switch persists in work queue");
                    visit.finish();
                    QElapsedTimer timer;timer.start();
                    button(w,"数据质控")->click();
                    auto qualityPage=workspace->currentWidget();
                    auto rerun=button(*qualityPage,"重新检查");
                    expect(rerun && !rerun->isEnabled(),"quality scan starts without blocking navigation");
                    qInfo()<<"Quality page open ms"<<timer.restart();
                    button(w,"医院与科室")->click();
                    qInfo()<<"Organization page open ms"<<timer.restart();
                    button(w,"数据质控")->click();
                    expect(workspace->currentWidget()==qualityPage,"reuse active quality scan");
                    qInfo()<<"Quality page return ms"<<timer.restart();
                    while(!rerun->isEnabled() && timer.elapsed()<30000)app.processEvents(QEventLoop::WaitForMoreEvents,50);
                    expect(rerun->isEnabled() && qualityPage->property("qualityAnswerCount").toInt()>0,"quality results displayed");
                    if(qEnvironmentVariableIsSet("AD_CAPTURE")){
                        for(auto label:w.findChildren<QLabel*>("transientNotice"))label->hide();
                        w.grab().save(qEnvironmentVariable("AD_CAPTURE")+"quality.png");
                    }
                    timer.restart();
                    button(w,"操作审计")->click();
                    auto logPage=workspace->currentWidget();
                    auto events=logPage->findChild<QTableWidget*>();
                    expect(events && events->rowCount()==100 && button(*logPage,"下一页")->isEnabled(),"audit first page");
                    qInfo()<<"Audit page open ms"<<timer.restart();
                    button(*logPage,"下一页")->click();
                    expect(events->property("offset").toInt()==100,"audit second page");
                    auto term=logPage->findChild<QLineEdit*>();
                    term->setText(events->item(0,3)->text());term->returnPressed();
                    expect(events->rowCount()>0 && events->property("offset").toInt()==0,"search across audit pages");
                    button(w,"医院与科室")->click();
                    auto org=workspace->currentWidget();
                    auto orgSearch=org->findChild<QLineEdit*>();
                    auto rename=button(*org,"修改名称");
                    expect(orgSearch && rename && rename->isEnabled(),"selected hospital actions");
                    orgSearch->setText("no-such-hospital");
                    expect(!rename->isEnabled() && !button(*org,"新增科室")->isEnabled() && button(*org,"新增机构")->isEnabled(),"filtered hospital actions");
                    orgSearch->clear();
                    org->findChild<QTableWidget*>()->selectRow(0);
                    expect(rename->isEnabled(),"reselect restores hospital actions");
                    button(w,"备份与恢复")->click();
                    expect(!siteSwitch->isVisible(),"backup is database-wide");
                    auto backup=w.findChild<QStackedWidget*>("workspacePages")->currentWidget();
                    expect(!button(*backup,"恢复所选备份…")->isEnabled(),"backup requires deliberate selection");
                    button(*backup,"立即备份")->click();
                    auto list=backup->findChild<QTableWidget*>();expect(list && list->rowCount()>0,"backup listed");
                    list->selectRow(0);expect(button(*backup,"恢复所选备份…")->isEnabled(),"selected backup");
                    if(qEnvironmentVariableIsSet("AD_UI_REVIEW")){
                        button(w,"查询与统计")->click();
                        auto query=w.findChild<QStackedWidget*>("workspacePages")->currentWidget();
                        button(*query,"重置")->click();button(*query,"查询")->click();
                        QApplication::processEvents();
                        auto results=query->findChild<QTableWidget*>();
                        expect(results->rowCount()>0,"populated query");
                        qInfo()<<"Query rows"<<results->rowCount();
                        for(auto notice:w.findChildren<QLabel*>("transientNotice"))notice->hide();
                        expect(w.grab().save(qEnvironmentVariable("AD_UI_REVIEW")+"search-full.png"),"full query screenshot");
                        for(auto b:query->findChildren<QPushButton*>())if(b->isVisible() && b->text().startsWith("按量表查看")){
                            b->click();QApplication::processEvents();
                            expect(b->isChecked() && results->height()>100,"breakdown does not obscure results");
                            expect(w.grab().save(qEnvironmentVariable("AD_UI_REVIEW")+"search-expanded.png"),"expanded query screenshot");
                            b->click();
                        }
                    }
                }
            };
            verifyHome("审核中心");Research::signOut();
            loginExample("study",2);verifyHome("数据概览");Research::signOut();
            loginExample("admin",1);verifyHome("用户与权限");Research::signOut();
            QSqlDatabase::database("adscale").close();return 0;
        }
        if(app.arguments().contains("--clinical")){testClinical(records);return 0;}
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
