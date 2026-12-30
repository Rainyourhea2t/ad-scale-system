#include "pages/notice.h"
#include "storage/workflow.h"
#include "shared/service_contract.h"
#include <QtWidgets>
#include "storage/assessmentvalidation.h"
#include <cmath>
#include "entry_style.h"
#include "guidedentry.h"
#include "stepentry.h"
using namespace AdScale;

namespace {
QJsonObject definition(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return {};
    return QJsonDocument::fromJson(file.readAll()).object();
}

class EntryDialog final : public QDialog {
public:
    using QDialog::QDialog;
    bool dirty=false;
    std::function<bool()> flush;
    void reject() override {
        if(flush && dirty){
            if(flush() || Notice::question(this,"保存失败","是否放弃未保存的修改并关闭？",
                QMessageBox::Yes|QMessageBox::No,QMessageBox::No)==QMessageBox::Yes) QDialog::reject();
            return;
        }
        if (!dirty || Notice::question(this,"放弃修改？","未保存的内容将丢失。确定离开当前量表？",
            QMessageBox::Yes|QMessageBox::No,QMessageBox::No)==QMessageBox::Yes)
            QDialog::reject();
    }
};

QString category(const QString &code)
{
    if (code=="SCD" || code=="SCDQ9" || code=="CDR") return "筛查与分期";
    if (QStringList{"ESS","PSQI","RBDSQ"}.contains(code)) return "睡眠";
    if (QStringList{"GDS","HAMA","HAMD17","NPI"}.contains(code)) return "情绪与行为";
    if (QStringList{"EHI","FAQ","ECOG"}.contains(code)) return "日常功能与利手";
    return "认知功能";
}

QString runEditor(QWidget *owner, IRecordService &service, AssessmentInput input, bool readOnly, Workflow *flow=nullptr, Task *task=nullptr, TaskItem *slotItem=nullptr)
{
    const auto form = ScaleCatalog::resolve(input.scaleCode,input.scaleVersion);
    EntryDialog dialog(owner);
    dialog.setObjectName("workspace");
    dialog.setWindowTitle(form["title"].toString());
    dialog.resize(QSize(1320,820).boundedTo(dialog.screen()->availableGeometry().size()-QSize(32,72)));
    dialog.setStyleSheet(entryStyle);
    auto patient=service.getPatient(input.patientId);
    if (!patient.data) { Notice::warning(owner,"无法读取患者",patient.message); return {}; }
    const auto &person=*patient.data;
    auto labelFor=[](QString text,QString name="") {
        auto l=new QLabel;
        l->setTextFormat(Qt::PlainText);
        l->setText(text);
        l->setObjectName(name);
        return l;
    };
    auto root=new QVBoxLayout(&dialog);
    root->setContentsMargins(0,0,0,0);
    root->setSpacing(0);
    auto top=new QWidget;
    top->setObjectName("top");
    auto bar=new QHBoxLayout(top);
    bar->setContentsMargins(20,12,20,12);
    bar->addWidget(labelFor(person.name+"    "+(person.localPatientNo.isEmpty()?person.patientId.left(8):person.localPatientNo),"brand"));
    bar->addStretch();
    bar->addWidget(labelFor(task?(readOnly?"量表复核  /  只读":task->kind+"  /  "+QString::number(task->done())+" / "+QString::number(task->items.size())+" 份量表已完成"):readOnly?"已提交  /  只读":input.expectedRevision>0?"更正正式记录":
        input.assessmentId.isEmpty()?"新建评估":"继续草稿"));
    bar->addStretch();
    bar->addSpacing(12);
    auto toggle=new QPushButton("收起摘要");
    bar->addWidget(toggle);
    root->addWidget(top);
    if(task && !readOnly && task->focus==input.scaleCode && !task->comment.isEmpty()){
        auto reason=new QPlainTextEdit;reason->setReadOnly(true);
        reason->setPlainText((task->phase=="returned"?"退回原因  ":"更正原因  ")+task->comment);
        reason->setMaximumHeight(68);reason->setStyleSheet("QPlainTextEdit{background:#fff6ed;color:#873b18;border:none;padding:6px 16px}");
        root->addWidget(reason);
    }
    auto work=new QHBoxLayout;
    work->setSpacing(16);
    work->setContentsMargins(12,14,16,14);
    root->addLayout(work,1);
    auto nav=new QListWidget;
    nav->setFixedWidth(228);
    nav->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    nav->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    work->addWidget(nav);
    AssessmentFilter filter;
    filter.patientId=input.patientId;
    filter.hospitalId=input.hospitalId;
    auto history=task?Result<QList<Assessment>>{}:service.findAssessments(filter);
    QMap<QString,Assessment> latest;
    if (history.data) for (const auto &r:*history.data)
        if (!latest.contains(r.scaleCode) || latest[r.scaleCode].updatedAt<r.updatedAt) latest[r.scaleCode]=r;
    QDir dir(":/storage/scales");
    QListWidgetItem *current=nullptr;
    for (QString group:{"认知功能","筛查与分期","日常功能与利手","情绪与行为","睡眠"}) {
        QListWidgetItem *heading=nullptr;

        for (auto file:dir.entryList({"*.json"},QDir::Files)) {
            auto d=definition(dir.filePath(file));
            auto code=d["scaleCode"].toString();
            if (category(code)!=group) continue;
            QString taskState;
            if(task){
                for(auto &part:task->items) if(part.input.scaleCode==code)
                    taskState=part.complete?"已完成":part.rev?"填写中":"未开始";
                if(taskState.isEmpty()) continue;
            }
            if(!heading){ heading=new QListWidgetItem(group,nav); heading->setFlags(Qt::NoItemFlags); }
            auto item=new QListWidgetItem(nav);
            item->setData(Qt::UserRole,code);
            item->setToolTip(d["title"].toString()+(task?" · 双击切换":" · 双击新建此量表"));
            QString state=task?taskState:!history.data?"未知":!latest.contains(code)?"无记录":
                latest[code].status==AssessmentStatus::Draft?"草稿":"已提交";
            item->setText(code+" "+d["title"].toString()+"\n"+state);
            if (code==input.scaleCode) current=item;
        }
    }
    nav->setCurrentItem(current);
    QTimer::singleShot(0,nav,[=]{nav->scrollToItem(current);});
    auto center=new QWidget;
    center->setObjectName("paper");
    auto layout=new QVBoxLayout(center);
    layout->setContentsMargins(18,18,18,12);
    layout->setSpacing(12);
    work->addWidget(center,1);
    auto aside=new QWidget;
    aside->setObjectName("aside");
    aside->setMinimumWidth(208);
    auto side=new QVBoxLayout(aside);
    side->setContentsMargins(18,20,18,16);
    side->setSpacing(13);
    auto panel=new QScrollArea;
    panel->setWidgetResizable(true);
    panel->setFixedWidth(238);
    panel->setFrameShape(QFrame::NoFrame);
    panel->setWidget(aside);
    panel->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    work->addWidget(panel);
    auto showSide=[=](bool on) {
        panel->setVisible(on);
        toggle->setText(on?"收起摘要":"展开摘要");
    };
    showSide(dialog.width()>=1100);
    QObject::connect(toggle,&QPushButton::clicked,&dialog,[=]{showSide(panel->isHidden());});
    auto title=labelFor(form["title"].toString()+"（"+input.scaleCode+"）","title");
    title->setWordWrap(true);
    auto heading=new QHBoxLayout;
    heading->addWidget(title,1);
    auto help=new QPushButton("量表说明");
    help->setShortcut(QKeySequence::HelpContents);
    QObject::connect(help,&QPushButton::clicked,&dialog,[&]{StepEntry::showHelp(&dialog,input.scaleCode);});
    heading->addWidget(help);
    heading->addWidget(labelFor(input.scaleCode+"   v"+input.scaleVersion,"muted"));
    layout->addLayout(heading);
    auto date=new QDateEdit(input.assessmentDate.isValid()?input.assessmentDate:QDate::currentDate());
    date->setCalendarPopup(true);
    date->setDisplayFormat("yyyy-MM-dd");
    date->setEnabled(!readOnly);
    auto tools=new QHBoxLayout;
    auto sections=new QComboBox;
    sections->setMinimumContentsLength(5);
    sections->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    tools->addWidget(sections,2);
    auto find=new QLineEdit;
    find->setPlaceholderText("查找题号或题目，回车定位");
    find->setClearButtonEnabled(true);
    tools->addWidget(find,3);
    tools->addWidget(labelFor("评估日期","muted"));
    tools->addWidget(date);
    layout->addLayout(tools);
    side->addWidget(labelFor("患者信息","h"));
    auto detail=[&](QString text) {
        auto l=labelFor(text);
        l->setWordWrap(true);
        l->setToolTip(text);
        l->setMinimumWidth(0);
        l->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
        side->addWidget(l);
    };
    detail(person.sex==Sex::Male?"男":person.sex==Sex::Female?"女":"性别未知");
    detail("出生    "+(person.birthDate.isValid()?person.birthDate.toString(Qt::ISODate):"未登记"));
    QString hospital=input.hospitalId;
    auto hospitals=service.listHospitals();
    if (hospitals.data) for (auto h:*hospitals.data) if (h.hospitalId==hospital) hospital=h.name;
    detail("医院    "+hospital);
    side->addSpacing(10);
    side->addWidget(labelFor("必填进度","h"));
    auto count=labelFor("","count");
    side->addWidget(count);
    auto meter=new QProgressBar;
    meter->setTextVisible(false);
    meter->setFixedHeight(6);
    side->addWidget(meter);
    auto required=labelFor("","muted");
    side->addWidget(required);
    auto next=new QPushButton("定位未填必填项");
    side->addWidget(next);
    auto score=labelFor("","h");
    score->setWordWrap(true);
    side->addWidget(score);
    side->addStretch();
    auto tip=labelFor(readOnly?"只读复核 · 内容不可修改":(task?"双击左侧量表切换。编辑停止 2 秒后自动暂存。":"目录显示同院最近记录。"),"muted");
    tip->setWordWrap(true);
    side->addWidget(tip);
    if (input.assessmentId.isEmpty() && input.scaleCode=="SCD") {
        input.answers["P01"]=person.name;
        if (person.birthDate.isValid()) input.answers["A3"]=person.birthDate.toString(Qt::ISODate);
        if (person.sex!=Sex::Unknown) input.answers["A1"]=person.sex==Sex::Male?"1":"2";
    }
    if (input.scaleCode=="AVLTH")
        layout->addWidget(new QLabel("N7 合计保存在本地。左右栏分别录入 0–12 的正确数，系统不拆分合计。"));
    if (input.scaleCode=="ECOG")
        layout->addWidget(new QLabel("平均分保存在本地，表内总分按纸表另填。"));
    QMap<QString,QPushButton*> reuseButtons;
    if(task && !readOnly){
        QStringList overlaps;
        for(const auto &part:task->items){
            auto code=part.input.scaleCode;
            if((input.scaleCode=="SCD" && (code=="SCDQ9" || code=="HAMD17")) ||
               (code=="SCD" && (input.scaleCode=="SCDQ9" || input.scaleCode=="HAMD17")))
            {
                overlaps << code;
                auto button=new QPushButton("核对并复用 "+code);
                button->setObjectName("reuse"+code);
                reuseButtons.insert(code,button);

            }
        }
        if(!overlaps.isEmpty()){
            auto links=new QHBoxLayout;
            for(auto button:reuseButtons)links->addWidget(button);
            layout->addLayout(links);
            layout->addWidget(labelFor("重复录入提醒 · 同一任务中的 "+overlaps.join("、")+
                " 与本表有重叠题目，请先核对测评来源。各表答案独立保存。","error"));
        }
    }
    if (input.scaleCode=="FAQ")
        layout->addWidget(new QLabel("患者与知情者共同填写。0 独立完成 · 1 需指导 · 2 部分依赖 · 3 完全依赖 · NA 不适用或从不做。"));
    if (input.scaleCode=="ESS")
        layout->addWidget(new QLabel("八项情境分写入公共库，手工总分保存在本地。"));
    if (input.scaleCode=="BNT")
        layout->addWidget(new QLabel("公共答卷至少需要第一项首次原答（已脱敏确认）或手工总分。逐题分数单独保存在本地。"));
    if (input.scaleCode=="EHI")
        layout->addWidget(new QLabel("每个动作按左手 / 右手填写 2/0、1/1 或 0/2。"));
    if (input.scaleCode=="RBDSQ")
        layout->addWidget(new QLabel("逐项填写是（1）或否（0）。第 6 题主项和四个子项分别照录，总分按纸表录入。"));
    for (auto l:center->findChildren<QLabel*>(Qt::FindDirectChildrenOnly)) l->setWordWrap(true);
    auto scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    auto body = new QWidget;
    auto grid = new QFormLayout(body);
    grid->setContentsMargins(0,0,12,20);
    grid->setVerticalSpacing(16);
    grid->setHorizontalSpacing(16);
    grid->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    grid->setFormAlignment(Qt::AlignTop);
    grid->setLabelAlignment(Qt::AlignLeft|Qt::AlignVCenter);
    scroll->setFrameShape(QFrame::NoFrame);
    QList<QLabel*> anchors;

    grid->setRowWrapPolicy(QFormLayout::WrapAllRows);
    scroll->setWidget(body);
    layout->addWidget(scroll,1);
    auto footer=new QWidget;
    footer->setObjectName("footer");
    auto bottom=new QHBoxLayout(footer);
    bottom->setContentsMargins(20,11,20,11);
    root->addWidget(footer);
    auto progress=labelFor("","muted");
    progress->setWordWrap(true);
    bottom->addWidget(progress,1);
    auto notice=labelFor("","muted");notice->setWordWrap(true);notice->hide();layout->addWidget(notice);
    auto message=labelFor("","error");
    message->setWordWrap(true);
    message->hide();
    layout->addWidget(message);
    QMap<QString,QWidget*> editors;
    QMap<QString,std::function<QJsonValue()>> readers;
    auto fields = entryFields(input.scaleCode,form["fields"].toArray());
    if (input.scaleCode=="SCD") input.answers=normalizeResidents(input.answers);
    bool ready=false;
    QStringList missing;
    QHash<QString,QLabel*> requiredLabels;
    QPushButton *finishAction=nullptr;
    auto updateActions=[&]{
        const bool pending=!missing.isEmpty();
        next->setEnabled(pending);
        if(!finishAction)return;
        const QString name=pending?"checkForm":"primary";
        if(finishAction->objectName()==name)return;
        finishAction->setObjectName(name);
        finishAction->setToolTip(pending?"仍有必填项未录入，点击可检查并定位问题":"检查填写内容并提交");
        finishAction->style()->unpolish(finishAction);
        finishAction->style()->polish(finishAction);
    };
    QTimer autosave;
    QPointer<StepEntry::Steps> steps;
    autosave.setSingleShot(true);
    QMap<QString,QPushButton*> overview;
    if(input.scaleCode=="CDR" || input.scaleCode=="AVLTH"){
        auto matrix=new QGridLayout;
        layout->insertLayout(layout->indexOf(scroll),matrix);
        int n=0;
        for(auto value:fields){
            auto field=value.toObject();
            auto key=field["id"].toString();
            if(field["supplemental"].toBool() || (input.scaleCode=="CDR" && !key.toInt()))continue;
            auto jump=new QPushButton;
            jump->setObjectName("overview_"+key);
            jump->setProperty("caption",input.scaleCode=="CDR"?field["label"].toString():"第 "+key.mid(1)+" 轮");
            overview.insert(key,jump);
            matrix->addWidget(jump,n/3,n%3);
            ++n;
        }
    }
    auto refresh = [&] {
        if (ready) { dialog.dirty=true; message->hide(); if(task && !readOnly) autosave.start(2000); }
        missing.clear();
        int must=0;
        QString summary;
        int filled=0, total=0;
        for (const auto &item : fields) {
            auto f=item.toObject();
            auto id=f["id"].toString();
            bool enabled=true;
            for (const auto &c:f["applicableWhen"].toArray()) {
                auto parent=c.toObject()["field"].toString();
                enabled &= editors[parent]->isEnabled() && c.toObject()["values"].toArray().contains(readers[parent]());
            }
            editors[id]->setEnabled(enabled);
            auto requiredLabel=requiredLabels.value(id);
            if(requiredLabel && !enabled)requiredLabel->setText("跳过");
            if (enabled) {
                ++total;
                auto answer=readers[id]();
                if(auto jump=overview.value(id)){
                    auto text=answer.isObject()?QString("特殊状态"):answer.isNull()?QString("未填"):answer.toVariant().toString();
                    jump->setText(jump->property("caption").toString()+" · "+text.left(8));
                }
                if (!answer.isNull()) ++filled;
                if (f["required"].toBool()) {
                    ++must;
                    if (answer.isNull()) missing.append(id);
                    if(requiredLabel)requiredLabel->setText(answer.isNull()?"必填":"已填");
                }
                if (f["label"].toString().contains("总分") && answer.isDouble())
                    summary+=f["label"].toString()+"  "+QString::number(answer.toDouble())+"\n";
            }
        }
        QString state=filled==0?"未填写":filled==total?"已填完":"填写中";
        if (current) current->setText(input.scaleCode+" "+form["title"].toString()+"\n"+(readOnly?(task?"只读":"已提交"):state));
        count->setText(QString("%1 / %2").arg(must-missing.size()).arg(must));
        meter->setRange(0,qMax(1,must));
        meter->setVisible(must>0);
        meter->setValue(must-missing.size());
        required->setText(QString("全部条目已录 %1 / %2").arg(filled).arg(total));
        updateActions();
        QString scoring=summary.isEmpty()?QString():"手录分数\n"+summary.trimmed();
        if(input.scaleCode=="ESS"){
            QJsonObject values;
            for(int n=1;n<=8;++n)values[QString::number(n)]=readers[QString::number(n)]();
            auto result=ScoreEngine::evaluate(input.scaleCode,input.scaleVersion,values);
            auto paper=readers["S01"]();
            scoring+=result?QString("\n计算合计   %1 / 24").arg(*result):"\n待 8 项有效后计算";
            if(result && paper.isDouble() && *result!=paper.toDouble())scoring+="\n手录与合计不符，请核对";
        }
        score->setVisible(!scoring.isEmpty());
        score->setText(scoring.trimmed());
        if(steps)steps->updateProgress();
        progress->setText(QString("%1    ·    必填剩余 %2 项")
            .arg(readOnly?"只读":dialog.dirty?"未保存":state).arg(missing.size()));
    };
    QString section;
    QList<QPair<QString,QWidget*>> locations;
    for (const auto &item:fields) {
        const auto f=item.toObject();
        const auto id=f["id"].toString(), type=f["type"].toString();
        auto value=input.answers.value(id);
        const bool extra=f["supplemental"].toBool();
        QString groupName=extra?"纸表补录 · "+f["source"].toString()+"（选填）":"量表条目";
        if(!extra && input.scaleCode=="NPI")
            groupName=id.contains('.')?"症状 "+id.section('.',0,0)+" · 有无、频率、严重度与照料苦恼":"总分复核";
        if(!extra && input.scaleCode=="CDR")groupName=id.toInt()?"六维度评定":"综合评定";
        if(!extra && input.scaleCode=="AVLTH")groupName="七轮正确词数 · 按原表顺序录入";
        if(!extra && input.scaleCode=="HAMD17")groupName=id.contains('.')?"17 项评分":"总分复核";
        if (!extra && input.scaleCode=="SCD") groupName=id.left(1)+" 组";
        if (!extra && input.scaleCode=="MOCAB") {
            const QString part=id.section('-',0,0);
            if (part=="1" || part=="3") groupName="执行功能与词语流畅性";
            else if (part=="4") groupName="定向";
            else if (part=="5" || part=="6") groupName="计算与抽象";
            else if (part=="7" || part=="8") groupName="延迟回忆与视知觉";
            else if (part=="9") groupName="命名";
            else if (part=="10") groupName="注意";
            else groupName="测试时间与总分";
        }
        if (section!=groupName || locations.size()%15==0) {
            section=groupName;
            auto text=section;
            if (sections->findText(section)>=0) text+=QString("（第 %1 项起）").arg(locations.size()+1);
            auto anchor=labelFor(text,"section");
            anchor->setWordWrap(true);
            anchors.append(anchor);
            sections->addItem(text);
            grid->addRow(anchor);
        }
        QWidget *editor=nullptr;
        if (extra && (type=="text" || type=="texts")) {
            editor=new QWidget;
            auto column=new QVBoxLayout(editor);
            column->setContentsMargins(0,0,0,0);
            auto raw=value.toObject().value("raw");
            auto line=new QLineEdit;
            auto empty=new QCheckBox("已施测，无原答词");
            empty->setVisible(type=="texts" && f["allowEmpty"].toBool());
            empty->setChecked(raw.isArray() && raw.toArray().isEmpty());
            line->setEnabled(!empty->isChecked());
            if (type=="texts") {
                QStringList words;
                for (const auto &word:raw.toArray()) words.append(word.toString());
                line->setText(words.join("｜"));
                line->setPlaceholderText("按顺序输入，用 ｜ 分隔，保留重复词");
            } else line->setText(raw.toString());
            auto reviewed=new QCheckBox("已核对脱敏并允许共享此原答");
            reviewed->setChecked(value.toObject()["reviewed"].toBool());
            column->addWidget(line);
            column->addWidget(empty);
            column->addWidget(reviewed);
            readers[id]=[line,empty,reviewed,type]() -> QJsonValue {
                auto text=line->text().trimmed();
                if (text.isEmpty() && !empty->isChecked()) return QJsonValue();
                QJsonValue answer=text;
                if (type=="texts") {
                    QJsonArray words;
                    if (!empty->isChecked()) for (const auto &word:text.split("｜")) words.append(word.trimmed());
                    answer=words;
                }
                return QJsonObject{{"raw",answer},{"reviewed",reviewed->isChecked()}};
            };
            QObject::connect(line,&QLineEdit::textChanged,&dialog,[&,reviewed]{reviewed->setChecked(false);refresh();});
            QObject::connect(empty,&QCheckBox::toggled,&dialog,[&,line,reviewed](bool on){
                line->setDisabled(on);
                reviewed->setChecked(false);
                refresh();
            });
        } else if (f.contains("parts") && !value.isString()) {
            editor=new QWidget;
            auto row=new QFormLayout(editor);
            QMap<QString,QLineEdit*> inputs;
            auto parts=f["parts"].toObject();
            for (const auto &key:parts.keys()) {
                auto line=new QLineEdit(value.toObject().value(key).toVariant().toString());
                inputs[key]=line;
                row->addRow(parts[key].toString(),line);
                QObject::connect(line,&QLineEdit::textChanged,&dialog,refresh);
            }
            readers[id]=[inputs] {
                QJsonObject answer;
                for (auto it=inputs.begin();it!=inputs.end();++it) {
                    const auto text=it.value()->text().trimmed();
                    if (text.isEmpty()) continue;
                    bool valid=false;
                    double n=text.toDouble(&valid);
                    answer[it.key()]=valid && std::isfinite(n)?QJsonValue(n):QJsonValue(text);
                }
                return answer.isEmpty()?QJsonValue():QJsonValue(answer);
            };
        } else if (type=="choice") {
            auto combo=new QComboBox;
            combo->addItem("未回答");
            for (auto v:f["options"].toArray()) combo->addItem(f["labels"].toObject().value(v.toString()).toString(v.toString()),v.toString());
            combo->setCurrentIndex(qMax(0,combo->findData(value.toString())));
            readers[id]=[combo] { return combo->currentIndex()>0?QJsonValue(combo->currentData().toString()):QJsonValue(); };
            QObject::connect(combo,&QComboBox::currentIndexChanged,&dialog,refresh);
            editor=combo;
        } else if (type=="multiChoice") {
            editor=new QWidget;
            auto row=new QGridLayout(editor);
            QList<QCheckBox*> boxes;
            QStringList labels={"配偶","子女","孙子女","父母","其他","不适用"};
            for (auto v:f["options"].toArray()) {
                auto box=new QCheckBox(f["labels"].toObject().value(v.toString()).toString(labels.value(boxes.size(),v.toString())));
                box->setProperty("code",v.toString());
                box->setChecked(value.toArray().contains(v));
                row->addWidget(box,boxes.size()/3,boxes.size()%3);
                boxes.append(box);
            }
            const bool emptyAllowed=f["allowEmpty"].toBool();
            if (emptyAllowed) {
                auto none=new QCheckBox("已施测，选空");
                none->setChecked(value.isArray() && value.toArray().isEmpty());
                row->addWidget(none,boxes.size()/3,boxes.size()%3);
                boxes.append(none);
            }
            const bool exclusive=emptyAllowed || id=="A9.2";
            for (auto box:boxes) QObject::connect(box,&QCheckBox::toggled,&dialog,[&,boxes,box,exclusive](bool on){
                if (on && exclusive) for (auto other:boxes)
                    if (box!=other && (box==boxes.last() || other==boxes.last())) other->setChecked(false);
                refresh();
            });
            readers[id]=[boxes,emptyAllowed] {
                if (emptyAllowed && boxes.last()->isChecked()) return QJsonValue(QJsonArray{});
                QJsonArray a;
                for (auto box:boxes) if (box->isChecked()) a.append(box->property("code").toString());
                return a.isEmpty()?QJsonValue():QJsonValue(a);
            };
        } else {
            auto line=new QLineEdit(value.toVariant().toString());
            if (type=="date") line->setPlaceholderText("yyyy-MM-dd");
            if (type=="time") line->setPlaceholderText("HH:mm");
            if (type=="number") {
                QString hint=f["minimum"].toVariant().toString()+" 至 "+f["maximum"].toVariant().toString();
                if (f["allowedValues"].isArray()) {
                    QStringList values;
                    for (const auto &v:f["allowedValues"].toArray()) values.append(v.toVariant().toString());
                    hint=values.join(" / ");
                } else if (f["integer"].toBool()) hint+="（整数）";
                else if (f.contains("decimals")) hint+=QString("（最多 %1 位小数）").arg(f["decimals"].toInt());
                if (f["allowNA"].toBool()) hint+=" 或 NA";
                line->setPlaceholderText(hint);
            }
            readers[id]=[line,type] {
                const auto text=line->text().trimmed();
                if (text.isEmpty()) return QJsonValue();
                bool ok=false;
                double n=text.toDouble(&ok);
                return type=="number" && ok && std::isfinite(n)?QJsonValue(n):QJsonValue(text);
            };
            QObject::connect(line,&QLineEdit::textChanged,&dialog,refresh);
            editor=line;
        }
        editors[id]=editor;
        editor->setObjectName(id);
        auto display=extra?f["sourceNo"].toString():id;
        auto label=new QLabel(display+"  "+f["label"].toString());
        locations.append({id+" "+label->text(),editor});
        label->setTextFormat(Qt::PlainText);
        label->setWordWrap(true);
        label->setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Preferred);

        editor->setAccessibleName((f["required"].toBool()?"必填 ":"")+label->text());
        label->setBuddy(editor);
        if (QStringList{"MOCAB","MMSE","ESS","FAQ","HAMD17","ADASCOG"}.contains(input.scaleCode) && type=="number" && f["integer"].toBool()
            && f["minimum"]==0 && f["maximum"].isDouble() && f["maximum"].toInt()<=5
            && !f.contains("allowedValues") && !extra) {
            auto line=qobject_cast<QLineEdit*>(editor);
            editor=new QWidget;
            auto options=new QHBoxLayout(editor);
            options->setContentsMargins(0,0,0,0);
            line->setFixedWidth(62);
            line->setAlignment(Qt::AlignCenter);
            line->setPlaceholderText("手输");
            line->setToolTip("可直接输入分值，按回车跳到下一题");
            line->setProperty("quickScore",true);
            const int maximum=f["maximum"].toInt();
            for (int n=0;n<=maximum+int(f["allowNA"].toBool());++n) {
                auto value=n>maximum?QString("NA"):QString::number(n);
                auto option=new QPushButton(value);
                option->setMinimumWidth(44);
                option->setMinimumHeight(38);
                option->setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Fixed);
                option->setCheckable(true);
                option->setFocusPolicy(Qt::NoFocus);
                option->setChecked(line->text()==value);
                options->addWidget(option,1);
                QObject::connect(line,&QLineEdit::textChanged,option,[=](QString s){option->setChecked(s==value);});
                QObject::connect(option,&QPushButton::clicked,line,[=]{
                    line->setText(value);
                    option->setChecked(true);
                    line->setFocus();
                    line->selectAll();
                });
            }

            options->addSpacing(6);
            options->addWidget(line);
            editors[id]=editor;
        }
        if (type=="choice" || (type=="number" && f.contains("sourceOptions"))) label->setText(label->text()+"\n"+f["sourceOptions"].toString());
        auto question=new QHBoxLayout;
        question->setSpacing(8);
        if(f["required"].toBool()){
            auto marker=labelFor("必填","fieldState");
            marker->setAlignment(Qt::AlignCenter);
            requiredLabels.insert(id,marker);
            question->addWidget(marker,0,Qt::AlignTop);
        }
        question->addWidget(label,1);
        grid->addRow(question);
        const bool group=input.scaleCode=="MOCAB" && (id.startsWith("4-") || id.startsWith("6-") || id.startsWith("9-"));
        if (!group && !f.contains("parts") && (extra || type!="multiChoice")) {
            auto wrapper=new QWidget;
            auto row=new QHBoxLayout(wrapper);
            row->setContentsMargins(0,0,0,0);
            auto state=new QComboBox;
            state->setFixedWidth(124);
            state->setAccessibleName(display+" 答题状态");
            state->addItem("正常录入");
            const QStringList states={"blank","unknown","not_tested","not_checked","not_obtained","not_applicable",
                "na","skipped","refused","unable","no_informant","informant_refused"};
            const QStringList labels={"明确留白","不知道","未施测","未检查","未取得","不适用","NA","按规则跳过",
                "拒答","无法完成","无知情者","知情者拒答"};
            for (int i=0;i<states.size();++i) state->addItem(labels[i],states[i]);
            state->setCurrentIndex(qMax(0,state->findData(value.toObject().value("answer_state").toString())));
            editor->setEnabled(state->currentIndex()==0);
            row->addWidget(editor,1);
            row->addWidget(state);
            auto read=readers[id];
            readers[id]=[state,read]() -> QJsonValue {
                if (!state->currentIndex()) return read();
                return QJsonObject{{"answer_state",state->currentData().toString()}};
            };
            QObject::connect(state,&QComboBox::currentIndexChanged,&dialog,[&,editor](int index){
                editor->setEnabled(index==0);
                refresh();
            });
            editors[id]=wrapper;
            grid->addRow(wrapper);
        } else grid->addRow(editor);
    }
    refresh();
    ready=true;
    if (!readOnly) {
        for (auto line:body->findChildren<QLineEdit*>()) {
            QObject::connect(line,&QLineEdit::returnPressed,&dialog,[line,body]{
                auto w=line->nextInFocusChain();
                while (w!=line) {
                    if (body->isAncestorOf(w) && w->isEnabled() && w->isVisible()
                        && (w->focusPolicy()&Qt::TabFocus) && qobject_cast<QLineEdit*>(w)) {
                        w->setFocus();
                        static_cast<QLineEdit*>(w)->selectAll();
                        break;
                    }
                    w=w->nextInFocusChain();
                }
            });
        }
    }
    QObject::connect(date,&QDateEdit::dateChanged,&dialog,refresh);
    for (auto box:body->findChildren<QCheckBox*>())
        QObject::connect(box,&QCheckBox::clicked,&dialog,[&]{dialog.dirty=true;refresh();});
    auto locate=[&](QWidget *w) {
        if (!w) return;
        scroll->ensureWidgetVisible(w,10,80);
        if (w->focusPolicy()!=Qt::NoFocus) w->setFocus();
        else for (auto child:w->findChildren<QWidget*>())
            if (child->isEnabled() && child->focusPolicy()!=Qt::NoFocus) { child->setFocus(); break; }
    };
    QObject::connect(next,&QPushButton::clicked,&dialog,[&,last=QString()]() mutable {
        if (missing.isEmpty()) return;
        last=missing[(missing.indexOf(last)+1)%missing.size()];
        locate(editors.value(last));
    });
    for(auto key:overview.keys())
        QObject::connect(overview[key],&QPushButton::clicked,&dialog,[&,key]{locate(editors.value(key));});
    QObject::connect(sections,&QComboBox::activated,&dialog,[=](int i){
        scroll->verticalScrollBar()->setValue(anchors.at(i)->y());
    });
    QObject::connect(scroll->verticalScrollBar(),&QScrollBar::valueChanged,&dialog,[=](int y){
        int i=0;
        while (i+1<anchors.size() && anchors[i+1]->y()<=y+4) ++i;
        sections->setCurrentIndex(i);
    });
    QObject::connect(find,&QLineEdit::returnPressed,&dialog,[&,position=-1,previous=QString()]() mutable {
        const auto term=find->text().trimmed();
        if (term.isEmpty()) return;
        if (term!=previous) position=-1;
        previous=term;
        for (int i=0;i<locations.size();++i) {
            position=(position+1)%locations.size();
            if (!locations[position].first.contains(term,Qt::CaseInsensitive)) continue;
            scroll->ensureWidgetVisible(locations[position].second,20,90);
            notice->setText(locations[position].first.left(78)); notice->show();
            return;
        }
        notice->setText("未找到对应题目"); notice->show();
    });
    if (readOnly) {body->setEnabled(false);date->setEnabled(false);}
    QString switchTo;
    auto collect=[&]{
            input.assessmentDate=date->date();
            for (auto it=editors.begin();it!=editors.end();++it)
            {
                auto answer=it.value()->isEnabled()?readers[it.key()]():QJsonValue();
                if (it.key().startsWith("paper.") && answer.isNull()) input.answers.remove(it.key());
                else input.answers[it.key()]=answer;
            }
    };
    auto checkDate=[&]{
        if(person.birthDate.isValid() && date->date()<person.birthDate){
            date->setFocus();
            message->setText("评估日期早于患者出生日期，请核对。");
            message->show();
            return false;
        }
        return true;
    };
    auto persist=[&](bool finish){
        if(finish && !checkDate())return false;
        autosave.stop();
        collect();
        TaskItem candidate=*slotItem;
        candidate.input=input;
        candidate.scroll=scroll->verticalScrollBar()->value();
        try { flow->save(task->id,candidate,finish); }
        catch(const QString &error){ message->setText("保存失败 · "+error); message->show(); return false; }
        *slotItem=candidate;
        dialog.dirty=false;
        progress->setText((finish?"已完成  ":"已自动暂存  ")+QTime::currentTime().toString("HH:mm:ss")+QString("    ·    必填剩余 %1 项").arg(missing.size()));
        return true;
    };
    for(auto code:reuseButtons.keys()){
        QObject::connect(reuseButtons[code],&QPushButton::clicked,&dialog,[&,code]{
            if(dialog.dirty && !persist(false))return;
            for(const auto &src:task->items){
                if(src.input.scaleCode!=code)continue;
                auto plan=Workflow::preview(src.input,slotItem->input);
                QDialog review(&dialog);
                review.setWindowTitle(code+" → "+input.scaleCode+" · 同任务答案核对");
                auto column=new QVBoxLayout(&review);
                auto info=new QLabel(QString("可填入 %1 项。仅在确认来自同一次测评时复用。总分和特殊状态不复制，复用后请复核并重新完成本表。").arg(plan.patch.size()));
                info->setWordWrap(true);
                column->addWidget(info);
                auto details=new QPlainTextEdit;
                details->setReadOnly(true);
                details->setPlainText(plan.lines.isEmpty()?"没有可用答案，请检查来源表及评估日期。":plan.lines.join("\n"));
                column->addWidget(details);
                auto buttons=new QDialogButtonBox;
                auto apply=buttons->addButton("确认复用",QDialogButtonBox::AcceptRole);
                apply->setEnabled(!plan.patch.isEmpty());
                buttons->addButton("独立填写",QDialogButtonBox::RejectRole)->setDefault(true);
                QObject::connect(buttons,&QDialogButtonBox::accepted,&review,&QDialog::accept);
                QObject::connect(buttons,&QDialogButtonBox::rejected,&review,&QDialog::reject);
                column->addWidget(buttons);
                review.resize(qMin(580,dialog.width()),qMin(440,dialog.height()));
                if(!review.exec())return;
                try{flow->reuse(task->id,*slotItem,code,src.rev,plan.patch);}
                catch(const QString &error){message->setText(error);message->show();return;}
                switchTo=input.scaleCode;
                dialog.accept();
                return;
            }
        });
    }
    if(task) {
        QTimer::singleShot(0,&dialog,[&]{scroll->verticalScrollBar()->setValue(slotItem->scroll);});
        if(!readOnly){
            dialog.flush=[&]{return persist(false);};
            QObject::connect(&autosave,&QTimer::timeout,&dialog,[&]{if(dialog.dirty) persist(false);});
        }
    }
    auto actions=new QDialogButtonBox(QDialogButtonBox::Close);
    if(!readOnly){
        auto code=input.scaleCode;
        auto guided=actions->addButton(StepEntry::caption(code),QDialogButtonBox::ActionRole);
        guided->setObjectName("guidedEntry");
        auto openSteps=[&,code](bool patient){
            if(code=="ESS" || code=="FAQ"){
                for(int n=1;n<=(code=="FAQ"?10:8);++n){
                    const auto id=QString::number(n);
                    if(!readers.contains(id) || readers[id]().isObject()){
                        message->setText("请先核对第 "+id+" 项的答题状态。自填模式仅支持正常录入。");
                        message->show();
                        locate(editors.value(id));
                        return;
                    }
                }
            }
            {
                StepEntry::Steps page(&dialog,code,patient,Research::isDemoSession() || !Access::enforced,
                                      fields,editors,readers,grid);
                if(!page.start()){
                    message->setText("当前没有可直接填写的题目，请核对适用条件和答题状态。");
                    message->show();
                    return;
                }
                steps=&page;
                if(patient){
                    page.setWindowFlag(Qt::FramelessWindowHint);
                    page.setWindowState(Qt::WindowFullScreen);
                }
                page.exec();
                steps=nullptr;
            }
            if(task && dialog.dirty && !persist(false))return;
            QString note=task?"已返回量表，请核对回答和未填项。":"已返回量表，请核对后保存草稿或提交。";
            if(code=="GDS")note+=" 患者原答与评分分开记录，请按纸表核对各项评分。";
            if(code=="PSQI")note+=" 请核对同伴观察、文字补录和因子评分。";
            notice->setText(note);
            notice->show();
        };
        if(code=="SCD"){
            auto menu=new QMenu(guided);
            menu->addAction("医生分段录入",&dialog,[openSteps]{openSteps(false);});
            menu->addAction("患者自填 D 组（SCD-Q9）",&dialog,[openSteps]{openSteps(true);});
            guided->setMenu(menu);
        }else QObject::connect(guided,&QPushButton::clicked,&dialog,[openSteps,code]{openSteps(StepEntry::respondent(code));});
    }
    actions->button(QDialogButtonBox::Close)->setText(readOnly?"关闭":task?"保存并退出":"取消");
    bottom->addWidget(actions);
    QObject::connect(actions,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    if (!readOnly) for (auto mode:{SaveMode::Draft,SaveMode::Submit}) {
        if (input.expectedRevision>0 && mode==SaveMode::Draft) continue;
        if(task && mode==SaveMode::Draft)continue;
        auto button=actions->addButton(mode==SaveMode::Draft?"保存草稿":task?"完成本表":"正式提交",QDialogButtonBox::ActionRole);
        if (mode==SaveMode::Submit) {
            finishAction=button;
            updateActions();
        }
        QObject::connect(button,&QPushButton::clicked,&dialog,[&,mode] {
            if(mode==SaveMode::Submit && !checkDate())return;
            collect();
            auto checked=validateAssessmentAnswers(input.scaleCode,input.scaleVersion,input.answers,mode);
            if (!checked.ok()) {
                int row=0;
                if(checked.fieldErrors.size()>1){
                    QDialog issues(&dialog);
                    issues.setWindowTitle(QString("发现 %1 项问题 · 选择一项定位").arg(checked.fieldErrors.size()));
                    auto box=new QVBoxLayout(&issues);
                    auto list=new QListWidget;
                    for(const auto &problem:checked.fieldErrors)list->addItem(problem.message);
                    list->setCurrentRow(0);
                    box->addWidget(list);
                    auto go=new QPushButton("定位并修改");
                    box->addWidget(go);
                    QObject::connect(go,&QPushButton::clicked,&issues,&QDialog::accept);
                    QObject::connect(list,&QListWidget::itemActivated,&issues,&QDialog::accept);
                    issues.resize(640,360);
                    if(!issues.exec())return;
                    row=list->currentRow();
                }
                auto err=checked.fieldErrors.value(row);
                locate(editors.value(err.field.section('.',1)));
                message->setText(err.message.isEmpty()?checked.message:err.message);
                message->show();
                return;
            }
            if(task){
                if(!persist(true)) return;
                int i=0;
                while(i<task->items.size() && &task->items[i]!=slotItem) ++i;
                for(int step=1;step<task->items.size();++step){
                    auto &part=task->items[(i+step)%task->items.size()];
                    if(!part.complete){switchTo=part.input.scaleCode;break;}
                }
                dialog.accept();return;
            }
            if (mode==SaveMode::Submit && Notice::question(&dialog,"确认提交",
                person.name+"  ·  "+hospital+"  ·  "+input.scaleCode+"  ·  "+date->text()+
                (input.expectedRevision>0?"\n确认更正这份已提交记录？":"\n提交后将转为只读，修改需走更正流程。"),
                QMessageBox::Yes|QMessageBox::No,QMessageBox::No)!=QMessageBox::Yes) return;
            auto result=service.saveAssessment(input,mode);
            if (result.ok()) { Notice::toast(owner,mode==SaveMode::Draft?"草稿已保存":"评估已提交");dialog.accept(); return; }
            QString message=result.message;
            if (!result.fieldErrors.isEmpty()) {
                const auto err=result.fieldErrors.first();
                message+="\n"+err.message;
                auto widget=editors.value(err.field.section('.',1));
                if (widget) { scroll->ensureWidgetVisible(widget); widget->setFocus(); }
            }
            Notice::warning(&dialog,"保存失败",message);
        });
    }

    QObject::connect(nav,&QListWidget::itemActivated,&dialog,[&](QListWidgetItem *item) {
        auto code=item->data(Qt::UserRole).toString();
        if (code.isEmpty() || code==input.scaleCode) return;
        if(task){
            if(dialog.dirty && !readOnly && !persist(false)){nav->setCurrentItem(current);return;}
            switchTo=code;dialog.accept();return;
        }
        if(!owner->findChild<QComboBox*>("entryScale")) return;
        if (Notice::question(&dialog,"切换量表",
            "为 "+person.name+" 新建 "+code+" 评估？"+(dialog.dirty?QString("\n当前未保存的修改将丢失。"):QString()),
            QMessageBox::Yes|QMessageBox::No,QMessageBox::No)!=QMessageBox::Yes) {
            nav->setCurrentItem(current);
            return;
        }
        switchTo=code;
        dialog.accept();
    });
    for (auto button:dialog.findChildren<QPushButton*>()) button->setAutoDefault(false);
    dialog.exec();
    return switchTo;
}

void editForm(QWidget *owner,IRecordService &service,AssessmentInput input,bool readOnly)
{
    while (true) {
        auto code=runEditor(owner,service,input,readOnly);
        if (code.isEmpty()) return;
        auto scales=owner->findChild<QComboBox*>("entryScale");
        scales->setCurrentIndex(scales->findData(code));
        AssessmentInput fresh;
        fresh.patientId=input.patientId;
        fresh.hospitalId=input.hospitalId;
        fresh.scaleCode=code;
        fresh.scaleVersion="1.0";
        input=fresh;
        readOnly=false;
    }
}
}

QWidget *createEntry(QWidget *parent,IRecordService &service)
{
    auto page=new QWidget(parent);
    auto layout=new QVBoxLayout(page);
    auto hospital=new QComboBox;
    auto patient=new QComboBox;
    auto scale=new QComboBox;
    scale->setObjectName("entryScale");
    auto history=new QListWidget;
    auto start=new QPushButton("开始新评估");
    auto load=new QPushButton("继续草稿 / 查看已提交记录");
    auto grid=new QFormLayout;
    grid->addRow("评估医院",hospital);
    grid->addRow("患者",patient);
    grid->addRow("量表",scale);
    layout->addLayout(grid);
    layout->addWidget(start);
    layout->addWidget(new QLabel("该患者的历史评估"));
    layout->addWidget(history);
    layout->addWidget(load);
    auto correct=new QPushButton("更正选中的正式记录");
    layout->addWidget(correct);
    QDir dir(":/storage/scales");
    for (const auto &name:dir.entryList({"*.json"},QDir::Files)) {
        auto d=definition(dir.filePath(name));
        scale->addItem(d["scaleCode"].toString()+"   "+d["title"].toString(),d["scaleCode"].toString());
    }
    scale->setCurrentIndex(scale->findData("MOCAB"));
    auto update=[=,&service] {
        history->clear();
        start->setEnabled(patient->currentIndex()>=0);
        if (!start->isEnabled()) return;
        AssessmentFilter filter;
        filter.patientId=patient->currentData().toString();
        filter.hospitalId=hospital->currentData().toString();
        filter.scaleCode=scale->currentData().toString();
        auto records=service.findAssessments(filter);
        if (!records.data) return;
        for (const auto &r:*records.data) {
            auto item=new QListWidgetItem(r.assessmentDate.toString(Qt::ISODate)+"   "+r.scaleCode+
                (r.status==AssessmentStatus::Draft?"   草稿   ":"   已提交   ")+r.updatedAt.toLocalTime().toString("yyyy-MM-dd HH:mm:ss"),history);
            item->setData(Qt::UserRole,r.assessmentId);
        }
    };
    auto patients=[=,&service] {
        auto selected=patient->currentData();
        QSignalBlocker blocker(patient);
        patient->clear();
        PatientFilter filter;
        filter.hospitalId=hospital->currentData().toString();
        auto result=service.findPatients(filter);
        if (result.data) for (const auto &p:*result.data)
            patient->addItem(p.name+"   "+p.localPatientNo+"   "+p.patientId.left(8),p.patientId);
        patient->setCurrentIndex(qMax(0,patient->findData(selected)));
        update();
    };
    auto refresh=[=,&service] {
        auto selected=hospital->currentData();
        QSignalBlocker blocker(hospital);
        hospital->clear();
        auto result=service.listHospitals();
        if (result.data) for (const auto &h:*result.data) hospital->addItem(h.name,h.hospitalId);
        hospital->setCurrentIndex(qMax(0,hospital->findData(selected)));
        patients();
    };
    QObject::connect(hospital,&QComboBox::currentIndexChanged,page,patients);
    QObject::connect(patient,&QComboBox::currentIndexChanged,page,update);
    QObject::connect(scale,&QComboBox::currentIndexChanged,page,update);
    QObject::connect(static_cast<QStackedWidget*>(parent),&QStackedWidget::currentChanged,page,[=]{if(page->isVisible()) refresh();});
    QObject::connect(start,&QPushButton::clicked,page,[=,&service] {
        AssessmentInput input;
        input.patientId=patient->currentData().toString();
        input.hospitalId=hospital->currentData().toString();
        input.scaleCode=scale->currentData().toString();
        input.scaleVersion="1.0";
        editForm(page,service,input,false);
        update();
    });
    QObject::connect(load,&QPushButton::clicked,page,[=,&service] {
        if (!history->currentItem()) return;
        auto result=service.getAssessment(history->currentItem()->data(Qt::UserRole).toString());
        if (!result.data) return;
        auto r=*result.data;
        AssessmentInput input{r.assessmentId,r.patientId,r.hospitalId,r.scaleCode,r.scaleVersion,r.assessmentDate,r.answers};
        editForm(page,service,input,r.status==AssessmentStatus::Submitted);
        update();
    });
    QObject::connect(correct,&QPushButton::clicked,page,[=,&service] {
        if (!history->currentItem()) return;
        auto result=service.getAssessment(history->currentItem()->data(Qt::UserRole).toString());
        if (!result.data || result.data->status!=AssessmentStatus::Submitted) return;
        const auto &r=*result.data;
        AssessmentInput input{r.assessmentId,r.patientId,r.hospitalId,r.scaleCode,r.scaleVersion,r.assessmentDate,r.answers};
        input.expectedRevision=r.revision;
        editForm(page,service,input,false);
        update();
    });
    refresh();
    return page;
}

QString editTask(QWidget *owner, AdScale::IRecordService &records, Workflow &flow, Task &task,QString code){
    QString last;
    while(!code.isEmpty()){
        auto pos=std::find_if(task.items.begin(),task.items.end(),[&](const TaskItem &part){return part.input.scaleCode==code;});
        if(pos==task.items.end())break;
        last=code;
        code=runEditor(owner,records,pos->input,!task.editable(code),&flow,&task,&*pos);
    }
    return last;
}
void viewRecord(QWidget *owner,AdScale::IRecordService &records,const Assessment &r){
    AssessmentInput input{r.assessmentId,r.patientId,r.hospitalId,r.scaleCode,r.scaleVersion,r.assessmentDate,r.answers};
    runEditor(owner,records,input,r.status==AssessmentStatus::Submitted);
}
