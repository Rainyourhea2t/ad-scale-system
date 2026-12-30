#include "pages/notice.h"
#include "pages/research.h"
#include "storage/snapshots.h"
#include "pages/workstationtheme.h"
#include "mainwindow.h"
#include "pages/patientpage.h"
#include "pages/searchpage.h"
#include "storage/workflow.h"
#include <QtWidgets>
using namespace AdScale;
QString editTask(QWidget*,IRecordService&,Workflow&,Task&,QString);
void viewRecord(QWidget*,IRecordService&,const Assessment&);

#include "pages/clinicalpage.h"
namespace {
QLabel *label(QString text,QString role={}){
    auto w=new QLabel(text);w->setTextFormat(Qt::PlainText);w->setObjectName(role);return w;
}
QPushButton *button(QString text,QString role={}){
    auto w=new QPushButton(text);w->setObjectName(role);w->setCursor(Qt::PointingHandCursor);return w;
}
QTableWidget *table(QStringList titles){
    auto t=new QTableWidget(0,titles.size());
    t->setHorizontalHeaderLabels(titles);t->setShowGrid(false);
    t->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    t->horizontalHeader()->setDefaultAlignment(Qt::AlignLeft|Qt::AlignVCenter);
    t->verticalHeader()->hide();t->verticalHeader()->setDefaultSectionSize(43);
    t->setSelectionBehavior(QAbstractItemView::SelectRows);
    t->setSelectionMode(QAbstractItemView::SingleSelection);
    t->setEditTriggers(QAbstractItemView::NoEditTriggers);
    return t;
}
void row(QTableWidget *t,QStringList values,QString id){
    int r=t->rowCount(),c=0;t->insertRow(r);
    for(auto v:values){
        auto i=new QTableWidgetItem(v);i->setData(Qt::UserRole,id);i->setToolTip(v);
        auto ink=statusInk(v);
        if(ink.isValid())i->setForeground(ink);
        t->setItem(r,c++,i);
    }
}
QString selected(QTableWidget *t){
    const int row=t->currentRow();
    if(row<0 || t->isRowHidden(row) || !t->selectionModel()->isRowSelected(row) || !t->item(row,0))return {};
    return t->item(row,0)->data(Qt::UserRole).toString();
}
QString status(const Task &t){
    if(t.state=="archived")return "已归档";
    if(t.state=="approved")return "待归档";
    if(t.phase=="returned")return "退回修改";
    if(t.phase=="correction")return "更正中";
    if(t.state=="pending")return "待审核";
    if(t.done()==t.items.size())return "待提交";
    for(auto &i:t.items) if(i.rev)return "填写中";
    return "未开始";
}
QStringList titles{"患者档案","评估任务","查询与统计","草稿管理","量表目录","我的工作","随访计划","审核中心","历史评估","趋势分析","评估报告","数据概览","数据质控","医院与科室","用户与权限","操作审计","量表版本","数据探索","备份与恢复"};
// Draw each navigation glyph on a common 20-unit grid, independent of the system font.
QIcon railIcon(int page){
    QPixmap pm(40,40);pm.fill(Qt::transparent);
    QPainter p(&pm);p.scale(2,2);p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(QColor("#385a68"),1.55,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
    auto line=[&](int x,int y,int u,int v){p.drawLine(x,y,u,v);};
    auto box=[&](int x,int y,int w,int h){p.drawRoundedRect(x,y,w,h,1.4,1.4);};
    switch(page){
    case 19:p.drawEllipse(QPoint(10,10),8,8);p.drawArc(7,5,6,6,-90*16,260*16);line(10,11,10,12);p.drawPoint(10,15);break;
    case 18:line(10,2,10,13);line(6,9,10,13);line(14,9,10,13);line(3,14,3,17);line(3,17,17,17);line(17,17,17,14);break;
    case 17:case 2:p.drawEllipse(QPoint(8,8),6,6);line(12,12,18,18);break;
    case 5:for(int x:{2,11})for(int y:{2,11})box(x,y,6,6);break;
    case 0:p.drawEllipse(QPoint(10,6),4,4);p.drawArc(3,12,14,11,0,180*16);break;
    case 1:box(3,3,14,15);box(7,1,6,4);line(6,10,9,13);line(9,13,14,8);break;
    case 6:box(2,4,16,13);line(2,8,18,8);for(int x:{6,14})line(x,2,x,6);break;
    case 7:p.drawEllipse(QPoint(10,10),8,8);line(6,10,9,13);line(9,13,14,7);break;

    case 4:box(2,3,16,14);line(10,3,10,17);break;
    case 11:case 12:for(int i=0;i<3;i++)box(2+i*6,11-i*4,4,6+i*4);break;
    case 13:box(3,2,14,16);line(10,5,10,11);line(7,8,13,8);break;
    case 14:p.drawEllipse(QPoint(7,6),3,3);p.drawArc(1,11,12,10,0,180*16);line(16,6,16,12);line(13,9,19,9);break;
    case 15:p.drawEllipse(QPoint(10,10),8,8);line(10,5,10,10);line(10,10,14,12);break;
    default:box(3,2,14,16);for(int y:{6,10,14})line(6,y,14,y);
    }
    p.end();pm.setDevicePixelRatio(2);return QIcon(pm);
}
class Desk final:public QWidget {
    IRecordService &records;
    bool demo;
    const bool clinicalDemo=Research::isDemoSession() && !demo;
    bool exampleScope=true;
    QList<QComboBox*> examplePickers;
    void setExampleScope(bool examples){
        exampleScope=examples;
        for(auto picker:examplePickers){
            QSignalBlocker guard(picker);
            picker->setCurrentIndex(examples?0:1);
            if(auto tabs=picker->parentWidget()->findChild<QTabBar*>())tabs->setCurrentIndex(picker->currentIndex());
        }
    }
    QString hospitalId,hospitalName;
    int activePage=5;
    QLabel *scopeText=label({},"siteLabel");
    QPushButton *switchSite=button({},"site");
    QMenu *siteMenu=new QMenu(switchSite);
    QList<QPushButton*> patientActions;
    QStackedWidget *pages=new QStackedWidget;
    QButtonGroup *nav=new QButtonGroup(this);
    QLabel *feedback=label({},"foot"), *detail=label({},"name"), *info=label({},"hint"), *person=label({},"name");
    QLineEdit *keyword=new QLineEdit;
    QTableWidget *patients=table({"院内编号","姓名","性别","出生日期"});
    QTableWidget *tasks=table({"患者","访视日期","评估类型","完成","状态"});
    QListWidget *timeline=new QListWidget,*parts=new QListWidget;
    QPushButton *open=button("开始评估","primary"), *send=button("核对并送审","primary");
    QComboBox *scope=new QComboBox;
    SearchPage *search;
    QString patient,taskId;
    QComboBox *phase=new QComboBox;
    QLineEdit *taskSearch=new QLineEdit;
    QHash<QString,QString> opinions;
    ClinicalViewState viewState;
    Research::Filters studyScope;
    QHash<QString,QString> lastScale;
    QLabel *taskEmpty=textNote();
    ClinicalPage *clinical=nullptr;
    QString recordId;
    int edition=0;
    QLabel *reviewNote=textNote();
    static QLabel *textNote(){auto l=label({},"hint");l->setWordWrap(true);return l;}
    QList<Task> rows;
    struct NavGroup { QPushButton* header; QList<int> pages; bool open=true; };
    QList<NavGroup> navGroups;
    QLineEdit *navFind=nullptr;
    bool simpleShell=false;
    void applyNavFilter(bool searchChanged=false){
        const QString key=navFind?navFind->text().trimmed():QString();
        for(auto &g:navGroups){
            bool any=false;
            for(int i:g.pages){auto b=nav->button(i);
                if(b && (key.isEmpty() || b->text().contains(key,Qt::CaseInsensitive))) any=true;}
            if(searchChanged && !key.isEmpty() && any) g.open=true;
            g.header->setText((g.open?"−  ":"+  ")+g.header->property("section").toString());
            g.header->setVisible(g.header->objectName()!="firstGroup" && !simpleShell && (key.isEmpty() || any));
            for(int i:g.pages) if(auto b=nav->button(i))
                b->setVisible(g.open && (key.isEmpty() || b->text().contains(key,Qt::CaseInsensitive)));
        }
    }
    Session session() const{return {Access::enforced?Access::login:"local",hospitalId,!demo};}
    Workflow workflow() const{return Workflow(session());}
    template<class F> void attempt(F fn){
        try{fn();}catch(const QString &error){Notice::warning(this,"操作未完成",error);}
    }
    void resetHospitalContext(){
        QSignalBlocker a(keyword),b(taskSearch),c(phase),d(scope);
        patient.clear();taskId.clear();recordId.clear();edition=0;
        opinions.clear();viewState={};lastScale.clear();
        keyword->clear();taskSearch->clear();phase->setCurrentIndex(0);scope->setCurrentIndex(1);
        setExampleScope(true);
    }
    void sites(int page){
        activePage=page;
        auto result=records.listHospitals();
        const auto hospitals=result.ok()?*result.data:QList<Hospital>{};
        const auto previous=hospitalId;
        auto find=[&](const QString &id){
            for(const auto &h:hospitals)if(h.hospitalId==id){
                hospitalId=id;hospitalName=h.name;return true;
            }
            return false;
        };
        if(!find(previous)){
            hospitalId.clear();hospitalName.clear();
            if(!hospitals.isEmpty()){
                if(Access::enforced)attempt([&]{
                    auto q=Access::run("SELECT site FROM accounts WHERE login=? AND enabled=1",{Access::login});
                    if(q.next())find(q.value(0).toString());
                });
                if(hospitalId.isEmpty())find(hospitals.first().hospitalId);
            }
            if(!previous.isEmpty())resetHospitalContext();
        }
        const bool clinical=page<11 && page!=2;
        const bool choice=clinical && hospitals.size()>1;
        QString caption=hospitalName;
        if(!result.ok())caption="机构加载失败";
        else if(demo)caption="只读演示";
        else if(page==18)caption="当前数据库";
        else if(!clinical && page!=11 && page!=17 && page!=2)caption="全部机构";
        else if(hospitals.isEmpty())caption="暂无可用机构";
        else if(!clinical && hospitals.size()>1)caption=QString("已授权 %1 家机构").arg(hospitals.size());
        scopeText->setText(caption);scopeText->setToolTip(result.ok()?caption:result.message);
        scopeText->setVisible(!choice);
        switchSite->setVisible(choice);
        switchSite->setText(switchSite->fontMetrics().elidedText(hospitalName,Qt::ElideRight,109));
        switchSite->setToolTip("切换临床工作医院 · "+hospitalName);
        switchSite->setAccessibleName("切换临床工作医院，当前为"+hospitalName);
    }
    void selectHospital(const QString &id){
        if(id.isEmpty() || id==hospitalId || !Access::allowed(id))return;
        if(std::any_of(opinions.cbegin(),opinions.cend(),[](const QString &s){return !s.trimmed().isEmpty();}) &&
           Notice::question(this,"切换医院","切换后将清除未提交的审核意见，是否继续？",
               QMessageBox::Yes|QMessageBox::No,QMessageBox::No)!=QMessageBox::Yes)return;
        hospitalId=id;resetHospitalContext();
        // Patient-specific history cannot follow the user to a different hospital.
        const int target=activePage>=8?0:activePage;
        go(target,target==7 && Access::role()=="审核医生"?"review":"");
        if(hospitalId==id)Notice::toast(this,"已切换至 "+hospitalName);
    }
    void showPatients(){
        PatientFilter f; f.hospitalId=session().site;
        auto result=records.findPatients(f);
        const auto scroll=patients->verticalScrollBar()->value();
        QSignalBlocker guard(patients);patients->setRowCount(0);
        int focus=0;auto key=keyword->text().trimmed();

        if(result.ok())for(auto &p:*result.data){
            const auto scenario=DemoCases::scenario(p.hospitalId,p.localPatientNo);
            if(clinicalDemo && exampleScope && scenario.isEmpty())continue;
            if(!p.name.contains(key) && !p.localPatientNo.contains(key,Qt::CaseInsensitive)) continue;
            if(p.patientId==patient)focus=patients->rowCount();
            row(patients,{p.localPatientNo.isEmpty()?"—":p.localPatientNo,p.name,
                p.sex==Sex::Unknown?"未知":p.sex==Sex::Male?"男":"女",p.birthDate.isValid()?p.birthDate.toString(Qt::ISODate):"未知"},p.patientId);
        }
        if(patients->rowCount()){
            patients->selectRow(focus);patients->verticalScrollBar()->setValue(scroll);
            patients->scrollToItem(patients->item(focus,0),QAbstractItemView::EnsureVisible);
        }
        showPerson();
        feedback->setText(!result.ok()?result.message:patients->rowCount()?
            QString("本院患者   %1 人").arg(patients->rowCount())+(Access::edit()?"     ·     双击档案可编辑资料":""):
            !key.isEmpty()?QString("没有匹配的患者，请修改搜索条件"):
            Access::edit()?QString("暂无患者档案，点击「＋ 新建患者」开始建档"):QString("暂无患者档案"));
    }
    void showPerson(){
        auto id=selected(patients);if(patient!=id)taskId.clear();patient=id;
        timeline->clear();detail->setText("未选择患者");info->clear();
        for(auto b:patientActions)b->setEnabled(false);
        if(patient.isEmpty())return;
        auto p=records.getPatient(patient);if(!p.ok()){info->setText(p.message);return;}
        for(auto b:patientActions)b->setEnabled(true);
        detail->setText(p.data->name);
        info->setText(hospitalName+"    "+p.data->localPatientNo);
        QMultiMap<QString,QPair<QString,QString>> events;
        AssessmentFilter f;f.patientId=patient;
        auto history=records.findAssessments(f);
        QSet<QString> inVisits;
        if(!demo)attempt([&]{
            for(const auto &r:workflow().history(patient))if(!r.task.isEmpty())inVisits.insert(r.id);
        });
        if(history.ok())for(auto &r:*history.data)if(!inVisits.contains(r.assessmentId))
            events.insert(r.assessmentDate.toString(Qt::ISODate),{r.scaleCode+"   "+(r.status==AssessmentStatus::Draft?"历史草稿":"已提交"),"r"+r.assessmentId});
        if(!demo)attempt([&]{for(auto &t:workflow().list(patient))
            events.insert(t.day.toString(Qt::ISODate),{t.kind+"   "+status(t)+QString("   %1 / %2 份").arg(t.done()).arg(t.items.size()),"t"+t.id});});
        if(!demo)attempt([&]{for(auto &f:workflow().plans(patient))
            events.insert(f.due,{"随访 · "+(f.outcome.isEmpty()?"已预约":f.outcome),"f"+f.id});});
        auto it=events.end();
        while(it!=events.begin()){
            --it;
            auto w=new QListWidgetItem((it.key().isEmpty()?"日期未知":it.key())+"\n"+it.value().first,timeline);
            w->setData(Qt::UserRole,it.value().second);
        }
        if(!timeline->count()){timeline->addItem("暂无评估记录");timeline->item(0)->setFlags(Qt::NoItemFlags);}
    }
    void edit(bool create){
        if(session().site.isEmpty()){Notice::warning(this,"暂无机构","请联系管理员创建医院并为账号分配机构。");return;}
        if(!create && patient.isEmpty())return;
        auto id=editPatient(this,records,session().site,create?QString():patient);
        if(!id.isEmpty()){
            if(create && clinicalDemo)setExampleScope(false);
            patient=id;keyword->clear();showPatients();Notice::toast(this,create?"已新建患者":"患者资料已保存");
        }
    }
    void choosePatient(){
        if(!Access::edit())return;
        QDialog dialog(this);dialog.setWindowTitle("新建评估");dialog.resize(520,500);
        auto box=new QVBoxLayout(&dialog);box->setContentsMargins(24,22,24,22);box->setSpacing(14);
        auto head=new QHBoxLayout;box->addLayout(head);
        head->addWidget(label("选择患者","name"));head->addStretch();
        auto add=button("＋ 新建患者","link");head->addWidget(add);
        auto search=new QLineEdit;search->setPlaceholderText("搜索本院患者姓名或院内编号");
        search->setClearButtonEnabled(true);box->addWidget(search);
        auto grid=table({"患者","院内编号","出生日期"});box->addWidget(grid);
        auto info=label(hospitalName,"hint");box->addWidget(info);
        auto foot=new QHBoxLayout;box->addLayout(foot);foot->addStretch();
        auto cancel=button("取消"),next=button("下一步","primary");foot->addWidget(cancel);foot->addWidget(next);
        next->setEnabled(false);next->setDefault(true);add->setAutoDefault(false);
        PatientFilter f;f.hospitalId=session().site;
        if(f.hospitalId.isEmpty())throw QString("请先选择医院");
        auto people=records.findPatients(f);if(!people.ok())throw people.message;
        for(const auto &p:*people.data)row(grid,{p.name,p.localPatientNo,p.birthDate.toString(Qt::ISODate)},p.patientId);
        QString chosen;
        connect(search,&QLineEdit::textChanged,&dialog,[&](QString key){
            grid->clearSelection();grid->setCurrentCell(-1,-1);next->setEnabled(false);
            int matches=0;
            for(int i=0;i<grid->rowCount();++i){
                bool match=grid->item(i,0)->text().contains(key.trimmed(),Qt::CaseInsensitive) ||
                           grid->item(i,1)->text().contains(key.trimmed(),Qt::CaseInsensitive);
                grid->setRowHidden(i,!match);if(match)++matches;
            }
            info->setText(matches?hospitalName:"没有匹配的患者，可新建患者");
        });
        connect(grid,&QTableWidget::itemSelectionChanged,&dialog,[&]{next->setEnabled(!grid->selectedItems().isEmpty());});
        connect(grid,&QTableWidget::cellActivated,next,&QPushButton::click);
        connect(cancel,&QPushButton::clicked,&dialog,&QDialog::reject);
        connect(next,&QPushButton::clicked,&dialog,[&]{chosen=selected(grid);if(!chosen.isEmpty())dialog.accept();});
        connect(add,&QPushButton::clicked,&dialog,[&]{
            chosen=editPatient(&dialog,records,session().site,{});
            if(!chosen.isEmpty())dialog.accept();
        });
        search->setFocus();
        if(dialog.exec()==QDialog::Accepted){patient=chosen;taskId.clear();createTask();}
    }
    void createTask(){
        if(patient.isEmpty()){Notice::information(this,"选择患者","请先在患者档案选择一位患者");go(0);return;}
        auto p=records.getPatient(patient);if(!p.ok())throw p.message;
        QDialog d(this);d.setWindowTitle("创建评估任务");d.resize(590,650);
        auto layout=new QVBoxLayout(&d);layout->setContentsMargins(24,20,24,20);layout->setSpacing(12);
        layout->addWidget(label(p.data->name+"    "+p.data->localPatientNo+"   /   "+hospitalName,"name"));
        auto kind=new QComboBox;kind->addItems({"首次评估","定期随访","自定义评估"});
        auto day=new QDateEdit(QDate::currentDate());day->setCalendarPopup(true);day->setMaximumDate(QDate::currentDate());
        day->setDisplayFormat("yyyy-MM-dd");
        auto form=new QFormLayout;form->addRow("评估类型",kind);form->addRow("访视日期",day);
        auto preset=new QComboBox;preset->addItem("手动选择");
        auto map=workflow().templates();preset->addItems(map.keys());
        form->addRow("量表组合",preset);layout->addLayout(form);
        auto row=new QHBoxLayout;
        row->addWidget(label("选择量表 · 组合仅用于录入，不代表诊疗方案","hint"));
        row->addStretch();
        auto count=label("","hint");
        count->setObjectName("scaleCount");
        row->addWidget(count);
        auto all=button("全选"),clear=button("清空");
        for(auto b:{all,clear}){
            b->setAutoDefault(false);
            b->setStyleSheet("QPushButton{padding:3px 8px;color:#086c70} QPushButton:disabled{color:#83959e}");
            row->addWidget(b);
        }
        layout->addLayout(row);
        auto list=new QListWidget;list->setObjectName("scalePicker");layout->addWidget(list,1);
        for(auto code:ScaleCatalog::codes()){
            if(!Access::active(code,"1.0"))continue;
            auto item=new QListWidgetItem(code+"     "+ScaleCatalog::resolve(code)["title"].toString(),list);
            item->setData(Qt::UserRole,code);item->setCheckState(Qt::Unchecked);
        }
        auto name=new QLineEdit;name->setPlaceholderText("可选 · 输入名称，另存为本院常用组合");layout->addWidget(name);
        auto save=button("创建任务","primary");layout->addWidget(save);
        auto refreshSelection=[&](bool manual){
            if(manual){
                QSignalBlocker guard(preset);
                preset->setCurrentIndex(0);
            }
            int n=0;
            for(int i=0;i<list->count();++i)n+=list->item(i)->checkState()==Qt::Checked;
            count->setText(QString("已选 %1/%2").arg(n).arg(list->count()));
            all->setEnabled(n<list->count());
            clear->setEnabled(n>0);
            save->setEnabled(n>0);
        };
        auto applySelection=[&](bool manual,bool selectAll){
            QSignalBlocker guard(list);
            const auto codes=map.value(preset->currentText());
            for(int i=0;i<list->count();++i){
                auto item=list->item(i);
                bool checked=manual?selectAll:(preset->currentIndex()>0 && codes.contains(item->data(Qt::UserRole).toString()));
                item->setCheckState(checked?Qt::Checked:Qt::Unchecked);
            }
            refreshSelection(manual);
        };
        connect(all,&QPushButton::clicked,&d,[&]{applySelection(true,true);});
        connect(clear,&QPushButton::clicked,&d,[&]{applySelection(true,false);});
        connect(list,&QListWidget::itemChanged,&d,[&]{refreshSelection(true);});
        connect(preset,&QComboBox::currentIndexChanged,&d,[&]{applySelection(false,false);});
        refreshSelection(false);
        connect(save,&QPushButton::clicked,&d,[&]{attempt([&]{
            QStringList codes;
            for(int i=0;i<list->count();++i)if(list->item(i)->checkState()==Qt::Checked)codes<<list->item(i)->data(Qt::UserRole).toString();
            taskId=workflow().create(patient,kind->currentText(),day->date(),codes,name->text());
            d.accept();
        });});
        if(d.exec()){
            Notice::toast(this,"评估任务已创建");
            if(clinicalDemo && DemoCases::scenario(p.data->hospitalId,p.data->localPatientNo).isEmpty())
                setExampleScope(false);
            QSignalBlocker guard(scope);scope->setCurrentIndex(0);go(1);
        }
    }
    void showTasks(){
        QSignalBlocker guard(tasks);
        tasks->setRowCount(0);rows.clear();int focus=0;
        attempt([&]{
            const bool singlePatient=scope->currentIndex()==0 && !patient.isEmpty();
            const auto visits=workflow().list(singlePatient?patient:QString());
            const auto examples=clinicalDemo && exampleScope;

            const auto latest=examples && !singlePatient?DemoCases::latestVisits(visits):QSet<QString>{};
            for(const auto &t:visits){
                const auto scenario=DemoCases::scenario(t.site,t.number);
                if(examples && (scenario.isEmpty() || (!singlePatient && !latest.contains(t.id))))continue;
                if(phase->currentIndex()==1 && (t.state!="open" || status(t)=="未开始"))continue;
                if(phase->currentIndex()>1 && phase->currentText()!=status(t))continue;
                auto query=taskSearch->text().trimmed();
                if(!t.name.contains(query,Qt::CaseInsensitive) && !t.number.contains(query,Qt::CaseInsensitive))continue;
                if(taskId==t.id) focus=rows.size();
                rows<<t;
                row(tasks,{t.name,t.day.toString(Qt::ISODate),t.kind,
                    QString("%1 / %2").arg(t.done()).arg(t.items.size()),status(t)},t.id);
                tasks->item(rows.size()-1,0)->setData(Qt::UserRole+3,t.number);
                tasks->item(rows.size()-1,0)->setToolTip(t.name+" · "+t.number);
                auto type=tasks->item(rows.size()-1,2);
                type->setData(Qt::UserRole+3,"#"+t.id.left(8).toUpper());
                type->setToolTip(t.kind+"\n任务编号 "+t.id);
            }
        });
        if(!rows.isEmpty()){
            tasks->selectRow(focus);
            tasks->scrollToItem(tasks->item(focus,0),QAbstractItemView::EnsureVisible);
        }
        showParts();
        taskEmpty->setVisible(rows.isEmpty());
        taskEmpty->setText("没有匹配的任务。请更改筛选条件，或切换至全院患者。");
        feedback->setText(QString("共 %1 项任务    ·    整组送审后，需经审核归档才会发布到公共库").arg(rows.size()));
    }
    void showParts(){
        reviewNote->hide();reviewNote->clear();parts->clear();parts->hide();open->hide();send->hide();send->setEnabled(false);
        person->setText(rows.isEmpty()?QString():"请选择任务");
        int r=tasks->currentRow();if(r<0 || r>=rows.size() || selected(tasks).isEmpty())return;
        const auto &t=rows.at(r);
        patient=t.patient;taskId=t.id;
        reviewNote->setText("任务 #"+t.id.left(8).toUpper()+(t.focus.isEmpty()?QString():"\n"+status(t)+" · "+t.focus+"  "+t.comment));
        reviewNote->setToolTip("任务编号 "+t.id+"\n"+t.comment);
        reviewNote->show();
        person->setWordWrap(true);
        person->setText(t.name+"  "+t.number+"\n"+t.day.toString(Qt::ISODate)+" · "+t.kind);
        int next=-1,preferred=-1;
        for(auto &i:t.items){
            auto code=i.input.scaleCode;
            if(!Access::active(code,"1.0"))continue;
            if(!i.complete && next<0)next=parts->count();
            if(!i.complete && t.editable(code) && (code==t.focus || code==lastScale.value(t.id) || (preferred<0 && i.rev)))preferred=parts->count();
            auto item=new QListWidgetItem(code+"     "+(i.complete?"已完成":i.rev?"填写中":"未开始")+"\n"+
                ScaleCatalog::resolve(code)["title"].toString(),parts);
            item->setData(Qt::UserRole,code);
            item->setToolTip(item->text());
        }
        parts->setVisible(parts->count()>0);
        parts->setMaximumHeight(qMax(1,parts->count())*qMax(56,parts->sizeHintForRow(0))+2*parts->frameWidth());
        parts->setCurrentRow(preferred>=0?preferred:qMax(0,next));
        const bool writable=Access::edit() && t.state=="open";
        const bool ready=writable && next<0 && parts->count()>0 && t.done()==t.items.size();
        open->setVisible(parts->count()>0);
        open->setText(!writable?"查看量表":ready?"返回检查":status(t)=="未开始"?"开始评估":status(t)=="退回修改"?"修改退回量表":"继续填写");
        open->setObjectName(ready?"secondary":"primary");
        open->style()->unpolish(open);open->style()->polish(open);
        send->setVisible(ready);send->setEnabled(ready);
        send->setToolTip(t.state!="open"?"当前任务已送审或已归档，无需重复送审":next>=0?"本组仍有未完成的量表，填完后再整组送审":"整组提交给审核医生复核");
    }
    QWidget *console=nullptr;
    QHash<int,QWidget*> adminPages;
    QString adminRevision() const {
        try{
            auto q=Access::run("SELECT total_changes(),data_version FROM pragma_data_version");
            if(q.next())return Access::login+"/"+QDate::currentDate().toString(Qt::ISODate)+"/"+q.value(0).toString()+"/"+q.value(1).toString();
        }catch(const QString &){}
        return {};
    }
    bool permitted(int i){
        if(demo)return i==2;
        if(!Access::enforced)return i<11;
        if(Access::admin())return true;
        if(Access::role()=="科研员")return i==11 || i==17;
        return i<11 && i!=2 && Access::clinical();
    }
    void home(){
        const auto role=Access::role();
        if(demo)go(2);
        else if(!Access::enforced)go(5);
        else if(role=="科研员")go(11,"reload");
        else if(role=="管理员")go(14,"reload");
        else if(role=="审核医生")go(7,"review");
        else go(5);
    }
    void go(int index,QString filter={},int report=0){
        if(!permitted(index))return;
        if(index==3){index=1;filter="working";}
        if(index==1 && filter!="resume"){
            QSignalBlocker a(phase),b(taskSearch);
            phase->setCurrentIndex(filter=="working"?1:filter=="waiting"?2:0);
            taskSearch->clear();
        }
        if(index<8 || filter=="all")recordId.clear();
        feedback->setVisible(index<5);sites(index);feedback->setText("正在加载「"+titles[index]+"」…");
        int active=(index>=8 && index<=10)?0:index;
        if(nav->button(active))nav->button(active)->setChecked(true);
        for(auto &g:navGroups) if(g.pages.contains(active)){g.open=true;break;}
        applyNavFilter();

        if(index>=11){
            const bool managed=index>=12 && index<=16;
            const auto revision=managed?adminRevision():QString();
            auto cached=adminPages.value(index);
            if(!managed && console && pages->currentWidget()==console && console->property("consoleIndex").toInt()==index && filter!="reload")return;
            feedback->setText(index==11?"研究范围按左侧机构多选及当前授权确定，导出时重新校验。":"管理员视图    /    全部机构");
            if(console && !adminPages.values().contains(console)){
                pages->removeWidget(console);console->deleteLater();
            }
            if(cached && (revision.isEmpty() || cached->property("revision").toString()!=revision || filter=="reload")){
                adminPages.remove(index);pages->removeWidget(cached);cached->deleteLater();cached=nullptr;
            }
            console=cached;
            if(!console){
                console=Research::page(index,studyScope);
                console->setProperty("consoleIndex",index);
                if(managed){
                    console->setProperty("revision",revision);
                    adminPages.insert(index,console);
                }
                pages->addWidget(console);
            }
            pages->setCurrentWidget(console);
            return;
        }
        if(index>=5){
            auto old=clinical;
            clinical=new ClinicalPage(records,session(),patient,taskId,recordId,edition,index,titles[index],filter,report,opinions,
                clinicalDemo,exampleScope,[this](bool examples){setExampleScope(examples);},viewState,
                [this,index](int dest){
                QString mode=clinical->property("filter").toString();
                clinical->setProperty("filter",QVariant());
                if(mode=="new"){attempt([this]{choosePatient();});return;}
                if(clinicalDemo && (dest==0 || dest==1) && !patient.isEmpty()){
                    auto selectedPatient=records.getPatient(patient);
                    if(selectedPatient.ok() && DemoCases::scenario(selectedPatient.data->hospitalId,selectedPatient.data->localPatientNo).isEmpty())
                        setExampleScope(false);
                }
                if(dest==1){QSignalBlocker guard(scope);scope->setCurrentIndex(patient.isEmpty()?1:0);}
                go(dest,mode,dest==10?(index==9?2:(index==7 || index==6?1:0)):0);
            });
            pages->addWidget(clinical);pages->setCurrentWidget(clinical);
            if(old){pages->removeWidget(old);old->deleteLater();}
            feedback->setText(hospitalName+"    /    "+titles[index]+"     ·     "+(index==7 && !Access::enforced?"本地身份切换仅用于课程演示":"仅显示本院数据"));
            return;
        }
        if(index==1){
            const bool direct=filter=="entry" || filter=="send";
            if(filter!="resume")pages->widget(1)->setProperty("fromQueue",direct);
            const bool fromQueue=pages->widget(1)->property("fromQueue").toBool();
            pages->widget(1)->findChild<QPushButton*>("taskBack")->setText(fromQueue?"返回我的工作":"返回患者档案");
            if(patient.isEmpty()){QSignalBlocker guard(scope);scope->setCurrentIndex(1);}
            pages->widget(1)->findChild<QLabel*>("heading")->setText(titles[index]);
            const auto requestedTask=taskId;
            const int position=tasks->verticalScrollBar()->value();
            const int part=parts->currentRow();
            showTasks();
            if(filter=="resume" && taskId==requestedTask){
                tasks->verticalScrollBar()->setValue(position);
                if(part>=0 && part<parts->count())parts->setCurrentRow(part);
            }
            auto requestedAction=filter=="send"?send:filter=="entry"?open:nullptr;
            if(requestedAction && !requestedTask.isEmpty() && requestedTask==taskId){
                QTimer::singleShot(0,this,[this,requestedTask,requestedAction]{
                    if(pages->currentIndex()==1 && taskId==requestedTask && requestedAction->isVisible() && requestedAction->isEnabled())
                        requestedAction->click();
                });
            }
        }
        if(index==0){
            if(!patient.isEmpty() && !keyword->text().isEmpty()){
                auto person=records.getPatient(patient);
                if(person.ok() && !person.data->name.contains(keyword->text().trimmed()) &&
                   !person.data->localPatientNo.contains(keyword->text().trimmed(),Qt::CaseInsensitive)){
                    QSignalBlocker guard(keyword);keyword->clear();
                }
            }
            showPatients();
        }
        if(index==2 && pages->currentIndex()==2)search->refresh();
        if(index==2)feedback->setText(demo?"演示模式为虚构数据，可查询和导出，不写入业务库":"查询范围包含各院历史记录，任务草稿与待审内容不参与交换");
        pages->setCurrentIndex(index==4?3:index);
        if(index==2 && !demo)search->selectPatient(patient);
    }
public:
    Desk(IRecordService &r,IReportService &reports,bool isDemo):records(r),demo(isDemo){
        auto root=new QVBoxLayout(this);root->setContentsMargins(0,0,0,0);root->setSpacing(0);
        auto middle=new QHBoxLayout;middle->setSpacing(0);root->addLayout(middle,1);
        auto rail=new QFrame;rail->setFixedWidth(210);rail->setObjectName("rail");
        auto bar=new QVBoxLayout(rail);bar->setContentsMargins(10,20,10,12);bar->setSpacing(8);
        auto brand=new QHBoxLayout;bar->addLayout(brand);
        auto logo=label("A","logo");logo->setFixedSize(38,38);logo->setAlignment(Qt::AlignCenter);brand->addWidget(logo);
        auto identity=new QVBoxLayout;brand->addLayout(identity,1);
        identity->addWidget(label("AD 认知评估","brand"));
        scopeText->setWordWrap(true);scopeText->setMaximumWidth(138);
        identity->addWidget(scopeText);
        switchSite->setMenu(siteMenu);switchSite->setFixedWidth(138);
        siteMenu->setMinimumWidth(240);identity->addWidget(switchSite);
        connect(siteMenu,&QMenu::aboutToShow,this,[this]{
            siteMenu->clear();
            auto result=records.listHospitals();
            if(!result.ok()){siteMenu->addAction("无法读取机构列表")->setEnabled(false);return;}
            for(const auto &h:*result.data){
                auto action=siteMenu->addAction(h.name+"    "+h.hospitalId);
                action->setData(h.hospitalId);
                action->setCheckable(true);action->setChecked(h.hospitalId==hospitalId);
                action->setEnabled(h.hospitalId!=hospitalId);
            }
        });
        connect(siteMenu,&QMenu::triggered,this,[this](QAction *a){selectHospital(a->data().toString());});
        bar->addSpacing(14);
        auto content=new QWidget;content->setObjectName("navigation");
        auto scroll=new QScrollArea;scroll->setFrameShape(QFrame::NoFrame);scroll->setWidget(content);
        scroll->setWidgetResizable(true);scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        bar->addWidget(scroll,1);
        auto links=new QVBoxLayout(content);links->setContentsMargins(0,0,0,0);links->setSpacing(4);
        auto help=button("  帮助中心","plain");help->setObjectName("helpCenter");
        help->setIcon(railIcon(19));bar->addWidget(help);
        auto line=new QFrame;line->setObjectName("divider");line->setFixedHeight(1);bar->addWidget(line);
        if(!demo && Access::enforced){
            auto account=button(Access::login+" · "+Access::role(),"accountMenu");
            QPixmap avatar(60,60);avatar.fill(Qt::transparent);avatar.setDevicePixelRatio(2);
            QPainter paint(&avatar);paint.setRenderHint(QPainter::Antialiasing);paint.setPen(Qt::NoPen);
            paint.setBrush(QColor("#d3f3ed"));paint.drawEllipse(0,0,30,30);paint.setPen(QColor("#075e57"));
            paint.drawText(QRect(0,0,30,30),Qt::AlignCenter,Access::role().left(1));paint.end();
            account->setIcon(QIcon(avatar));account->setIconSize(QSize(30,30));
            auto menu=new QMenu(account);
            menu->setMinimumWidth(165);
            auto logout=menu->addAction("退出登录");logout->setObjectName("logout");
            account->setMenu(menu);account->setAccessibleName(account->text()+"，账号菜单");
            connect(logout,&QAction::triggered,this,[this]{
                QString prompt="退出 "+Access::login+" 并返回登录页？";
                if(std::any_of(opinions.cbegin(),opinions.cend(),[](const QString &v){return !v.trimmed().isEmpty();}))
                    prompt+="\n尚未提交的审核意见将被清除。";
                if(Notice::question(this,"退出登录",prompt)!=QMessageBox::Yes)return;
                attempt([this]{
                    Research::signOut();
                    window()->hide();
                    QCoreApplication::exit(42);
                });
            });
            bar->addWidget(account);
        }else bar->addWidget(label(demo?"只读演示":"本地评估员","user"));
        middle->addWidget(rail);middle->addWidget(pages,1);pages->setObjectName("workspacePages");
        simpleShell=demo || Access::role()=="科研员";
        navFind=new QLineEdit;navFind->setPlaceholderText("查找功能");navFind->setClearButtonEnabled(true);
        navFind->setToolTip("按名称筛选左侧功能菜单（不搜索患者）；按回车打开第一个匹配页");
        links->addWidget(navFind);navFind->hide();
        auto searchShortcut=new QShortcut(QKeySequence("Ctrl+K"),this);
        connect(searchShortcut,&QShortcut::activated,this,[=]{
            if(navFind->isVisible()){navFind->clear();navFind->hide();}
            else{rail->show();navFind->show();navFind->setFocus();}
        });
        auto addGroup=[&](QString name){
            int gi=navGroups.size();
            auto header=button("");links->addWidget(header);
            NavGroup ng;
            ng.header=header;header->setProperty("section",name);
            navGroups.append(ng);
            auto refresh=[=]{
                header->setText((navGroups[gi].open?"−  ":"+  ")+name);
                header->setStyleSheet(QString(
                    "QPushButton{text-align:left;padding:12px 12px 4px;border:none;background:transparent;"
                    "color:#526577;font-size:13px;font-weight:600;}"
                    "QPushButton:hover{background:#f4f8f9;}"));
            };
            refresh();
            connect(header,&QPushButton::clicked,this,[=]{navGroups[gi].open=!navGroups[gi].open;refresh();applyNavFilter();});
        };
        const bool admin=Access::enforced && Access::admin(), doctor=Access::role()=="审核医生";
        const QList<int> order=admin?QList<int>{13,14,12,16,18,15,5,0,1,7,6,2,11,17}:
            doctor?QList<int>{7,0,6,5,1}:QList<int>{5,0,6,1,7,2,11,17};
        for(int i:order){
            if(!permitted(i))continue;
            if(admin && i==13)addGroup("组织管理");
            if(admin && i==12)addGroup("数据管理");
            if(admin && i==15)addGroup("系统记录");
            if(admin && i==5){addGroup("临床工作");navGroups.last().open=false;navGroups.last().header->setText("+  临床工作");}
            if(i==2 || (i==11 && !permitted(2))){
                addGroup("数据与科研");
                if(admin){navGroups.last().open=false;navGroups.last().header->setText("+  数据与科研");}
            }
            if(navGroups.isEmpty()){addGroup("临床工作");navGroups.last().header->setObjectName("firstGroup");}
            if(!admin && i==(doctor?5:1)){
                addGroup("更多工作");navGroups.last().open=false;navGroups.last().header->setText("+  更多工作");
            }
            auto b=button("  "+titles[i],"nav");b->setCheckable(true);links->addWidget(b);nav->addButton(b,i);
            b->setProperty("pageIndex",i);
            b->setIcon(railIcon(i));b->setIconSize(QSize(18,18));b->setAccessibleName(titles[i]);
            if(!navGroups.isEmpty())navGroups.last().pages.append(i);
        }
        auto noMatch=label("没有匹配的功能","hint");noMatch->hide();links->addWidget(noMatch);
        connect(navFind,&QLineEdit::textChanged,this,[this,noMatch](const QString &text){
            applyNavFilter(true);
            const auto key=text.trimmed();
            for(auto b:nav->buttons())if(b->text().contains(key,Qt::CaseInsensitive)){noMatch->hide();return;}
            noMatch->setVisible(!key.isEmpty());
        });
        connect(navFind,&QLineEdit::returnPressed,this,[this]{
            const auto key=navFind->text().trimmed();
            for(auto &group:navGroups)for(int i:group.pages){
                auto b=nav->button(i);
                if(b && (key.isEmpty()?b->isVisible():b->text().contains(key,Qt::CaseInsensitive))){
                    b->click();return;
                }
            }
        });
        applyNavFilter();
        links->addStretch();
        auto collapse=new QShortcut(QKeySequence("Ctrl+B"),this);
        connect(collapse,&QShortcut::activated,this,[rail]{rail->setVisible(!rail->isVisible());});
        rail->setToolTip("Ctrl+K 查找功能    Ctrl+B 收起或展开导航");
        connect(nav,&QButtonGroup::idClicked,this,[this,scroll](int i){
            scroll->ensureWidgetVisible(nav->button(i),0,18);
            if(i==1){QSignalBlocker guard(scope);scope->setCurrentIndex(1);}
            if(i==7 && Access::role()=="审核医生"){taskId.clear();go(7,"review");return;}
            go(i);
        });
        auto addPage=[&](int index,QTableWidget *grid,QWidget *filter,QPushButton *action){
            auto w=new QWidget;auto body=new QVBoxLayout(w);body->setContentsMargins(32,28,32,18);body->setSpacing(16);
            auto controls=new QHBoxLayout;controls->setSpacing(12);
            controls->addWidget(label(titles[index],"heading"));controls->addStretch();
            if(index==1){
                phase->setObjectName("taskPhase");
                phase->addItems({"全部状态","草稿管理","未开始","填写中","退回修改","更正中","待提交","待审核","待归档","已归档"});
                phase->setToolTip("草稿管理包含已开始且仍可编辑的任务");
                taskSearch->setPlaceholderText("姓名或院内编号");taskSearch->setClearButtonEnabled(true);
                taskSearch->setMaximumWidth(220);controls->addWidget(taskSearch);
                controls->addWidget(phase);
                auto catalog=button("量表目录");controls->addWidget(catalog);
                connect(catalog,&QPushButton::clicked,this,[this]{go(4);});
            }
            if(filter)controls->addWidget(filter);
            if(action)controls->addWidget(action);
            body->addLayout(controls);
            if(clinicalDemo && (index==0 || index==1)){
                auto dataRow=new QHBoxLayout;
                auto picker=DemoCases::scopePicker(exampleScope);
                examplePickers.push_back(picker);
                picker->setParent(w);picker->hide();
                auto tabs=new QTabBar;tabs->setDrawBase(false);tabs->setExpanding(false);
                tabs->addTab("示例病例");tabs->addTab("全院数据");tabs->setCurrentIndex(picker->currentIndex());
                dataRow->addWidget(tabs);dataRow->addStretch();
                connect(tabs,&QTabBar::currentChanged,picker,&QComboBox::setCurrentIndex);
                connect(picker,&QComboBox::currentIndexChanged,tabs,&QTabBar::setCurrentIndex);
                body->addLayout(dataRow);
                connect(picker,&QComboBox::currentIndexChanged,this,[this,index](int choice){
                    setExampleScope(choice==0);
                    if(index==0)showPatients();
                    else {
                        QSignalBlocker guard(scope);scope->setCurrentIndex(1);
                        showTasks();
                    }
                });
            }
            auto split=new QHBoxLayout;split->setSpacing(14);split->addWidget(grid,1);body->addLayout(split,1);
            pages->addWidget(w);
            auto panel=new QFrame;panel->setObjectName("panel");panel->setFixedWidth(index==0?330:286);
            auto right=new QVBoxLayout(panel);right->setSpacing(12);right->setContentsMargins(15,18,15,15);
            split->addWidget(panel);return right;
        };
        keyword->setPlaceholderText("按姓名或院内编号检索");keyword->setClearButtonEnabled(true);keyword->setFixedWidth(255);
        auto create=button("＋  新建患者","primary");
        auto right=addPage(0,patients,keyword,create);
        patients->horizontalHeader()->setDefaultAlignment(Qt::AlignLeft|Qt::AlignVCenter);
        tasks->setObjectName("taskList");
        tasks->setItemDelegateForColumn(0,new IdentityDelegate(tasks));
        tasks->setItemDelegateForColumn(2,new IdentityDelegate(tasks));
        tasks->setItemDelegateForColumn(3,new ProgressDelegate(tasks));
        tasks->verticalHeader()->setDefaultSectionSize(58);
        tasks->horizontalHeader()->setSectionResizeMode(1,QHeaderView::Fixed);tasks->setColumnWidth(1,116);
        tasks->horizontalHeader()->setMinimumSectionSize(85);
        tasks->setItemDelegateForColumn(4,new StatusDelegate(tasks));
        tasks->horizontalHeader()->setDefaultAlignment(Qt::AlignLeft|Qt::AlignVCenter);
        auto modify=button("编辑资料"), start=button("创建评估任务","primary");
        patients->setObjectName("patientTable");
        right->addWidget(label("患者详情","hint"));right->addWidget(detail);right->addWidget(info);
        auto commands=new QHBoxLayout;right->addLayout(commands);
        commands->addWidget(modify);commands->addWidget(start);
        for(auto b:{create,modify,start})b->setVisible(Access::edit());
        patientActions<<modify<<start;
        auto results=new QHBoxLayout;right->addLayout(results);
        for(int i:{8,9,10}){
            auto link=button(titles[i],"link");results->addWidget(link);patientActions<<link;
            connect(link,&QPushButton::clicked,this,[this,i]{if(!patient.isEmpty()){recordId.clear();go(i);}});
        }
        right->addSpacing(6);
        right->addWidget(label("评估时间轴","sub"));right->addWidget(timeline,1);
        detail->setWordWrap(true);info->setWordWrap(true);
        connect(keyword,&QLineEdit::textChanged,this,[this]{showPatients();});
        connect(patients,&QTableWidget::itemSelectionChanged,this,[this]{showPerson();});
        if(Access::edit())connect(patients,&QTableWidget::cellDoubleClicked,this,[this]{edit(false);});
        connect(create,&QPushButton::clicked,this,[this]{edit(true);});
        connect(modify,&QPushButton::clicked,this,[this]{edit(false);});
        connect(start,&QPushButton::clicked,this,[this]{attempt([this]{createTask();});});
        connect(timeline,&QListWidget::itemActivated,this,[this](QListWidgetItem *w){
            auto ref=w->data(Qt::UserRole).toString();
            if(ref.startsWith("f")){go(6,"plan:"+ref.mid(1));return;}
            if(ref.startsWith("t")){taskId=ref.mid(1);QSignalBlocker guard(scope);scope->setCurrentIndex(0);go(1);}
            if(ref.startsWith("r")){
                auto result=records.getAssessment(ref.mid(1));
                if(result.ok()) viewRecord(this,records,*result.data);
                else Notice::warning(this,"无法打开评估记录",result.message);
                showPerson();
            }
        });
        scope->addItems({"当前患者","全院患者"});
        scope->setToolTip("只切换本页任务列表范围：当前患者便于核对单人任务，全院患者便于总览任务");
        auto all=button("返回患者档案","taskBack");
        auto sheet=addPage(1,tasks,scope,all);
        tasks->horizontalHeader()->setSectionResizeMode(0,QHeaderView::Stretch);
        parts->setObjectName("taskScales");
        parts->setAccessibleName("任务内量表");
        parts->setUniformItemSizes(true);
        parts->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
        parts->setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Expanding);
        reviewNote->setWordWrap(true);
        reviewNote->setMaximumHeight(66);
        sheet->addWidget(label("任务内量表","hint"));sheet->addWidget(person);sheet->addWidget(reviewNote);sheet->addWidget(parts,1);
        sheet->insertWidget(2,taskEmpty);
        sheet->addWidget(open);sheet->addWidget(send);
        sheet->addStretch(0);
        connect(parts,&QListWidget::currentRowChanged,this,[this](int index){
            const int r=tasks->currentRow();
            if(index<0 || r<0 || r>=rows.size())return;
            const auto &t=rows.at(r);
            if(!t.focus.isEmpty() && Access::edit() && t.state=="open")
                open->setText(t.editable(parts->item(index)->data(Qt::UserRole).toString())?"修改所选量表":"只读查看");
        });
        connect(phase,&QComboBox::currentIndexChanged,this,[this]{showTasks();});
        connect(taskSearch,&QLineEdit::textChanged,this,[this]{showTasks();});
        connect(all,&QPushButton::clicked,this,[this]{go(pages->widget(1)->property("fromQueue").toBool()?5:0);});
        connect(scope,&QComboBox::currentIndexChanged,this,[this]{showTasks();});
        connect(tasks,&QTableWidget::itemSelectionChanged,this,[this]{showParts();});
        connect(open,&QPushButton::clicked,this,[this]{
            if(!parts->currentItem() || tasks->currentRow()<0 || tasks->currentRow()>=rows.size())return;
            auto task=rows.at(tasks->currentRow());auto svc=workflow();
            if(!Access::edit())task.state="readonly";
            auto last=editTask(this,records,svc,task,parts->currentItem()->data(Qt::UserRole).toString());
            if(task.state=="open" && task.editable(last))lastScale.insert(task.id,last);
            showTasks();
        });
        connect(parts,&QListWidget::itemActivated,open,&QPushButton::click);
        connect(tasks,&QTableWidget::cellActivated,open,&QPushButton::click);
        connect(send,&QPushButton::clicked,this,[this]{
            if(tasks->currentRow()<0 || tasks->currentRow()>=rows.size())return;
            auto t=rows.at(tasks->currentRow());
            QDialog d(this);d.setWindowTitle("整组送审");d.setMinimumWidth(440);
            auto form=new QFormLayout(&d);
            auto condition=new QLineEdit(t.condition.isEmpty()?"常规":t.condition);
            auto note=new QPlainTextEdit;note->setPlaceholderText("评估过程及需要复核的事项");
            auto reason=new QLineEdit(&d);
            form->addRow("患者",label(t.name+" · "+t.number));form->addRow("访视日期",label(t.day.toString(Qt::ISODate)));
            QStringList codes;for(auto &i:t.items)codes<<i.input.scaleCode;
            auto included=label(codes.join("、"));included->setWordWrap(true);included->setMaximumWidth(360);
            form->addRow(QString("整组 %1 份").arg(codes.size()),included);
            form->addRow("评分条件",condition);form->addRow("评估备注",note);
            if(!t.focus.isEmpty())form->addRow("修改原因",reason);else reason->hide();
            auto ok=button("确认送审","primary");form->addRow(ok);
            connect(ok,&QPushButton::clicked,&d,[&]{attempt([&]{workflow().submit(t,note->toPlainText(),condition->text(),reason->text());d.accept();});});
            if(d.exec()){Notice::toast(this,"已送审，可在审核中心查看进度");go(7);}
        });
        search=new SearchPage(pages,&records,&reports,demo);pages->addWidget(search);

        auto scales=table({"量表编码","名称","版本","基础字段","含补录字段"});
        auto note=addPage(4,scales,nullptr,nullptr);
        auto back=button("返回评估任务");note->addWidget(back);
        connect(back,&QPushButton::clicked,this,[this]{go(1,"resume");});
        note->addWidget(label("量表定义","name"));
        auto source=label({},"hint");source->setWordWrap(true);note->addWidget(source);note->addStretch();
        scales->horizontalHeader()->setSectionResizeMode(1,QHeaderView::Stretch);
        for(int i:{0,2,3,4})scales->horizontalHeader()->setSectionResizeMode(i,QHeaderView::ResizeToContents);
        for(auto code:ScaleCatalog::codes()){
            auto d=ScaleCatalog::resolve(code);auto fields=d["fields"].toArray();
            row(scales,{code,d["title"].toString(),d["scaleVersion"].toString(),QString::number(fields.size()),
                QString::number(entryFields(code,fields).size())},code);
        }
        connect(scales,&QTableWidget::itemSelectionChanged,this,[=]{
            auto d=ScaleCatalog::resolve(selected(scales));
            source->setText(d["title"].toString()+"\n\n"+d["source"].toString()+"\n\n按纸表录入。可选补录项按授权共享，未采集项不替代为零。");
        });
        scales->selectRow(0);
        root->addWidget(feedback);
        connect(pages,&QStackedWidget::currentChanged,this,[this](int i){if(i==2)search->refresh();});
        sites(5);
        if(!demo && Access::clinical())showPatients();
        home();
    }
};
}
MainWindow::MainWindow(QWidget *parent,IRecordService *records,bool demo):QMainWindow(parent){
    setWindowTitle("AD 临床认知评估管理平台");
    resize(QSize(1390,850).boundedTo(screen()->availableGeometry().size()-QSize(20,60)));
    if(!records)return;
    reports_.emplace(*records);

    setCentralWidget(new Desk(*records,*reports_,demo));
    auto manual=new QAction("操作手册",this);addAction(manual);
    connect(findChild<QPushButton*>("helpCenter"),&QPushButton::clicked,manual,&QAction::trigger);
    manual->setShortcut(QKeySequence::HelpContents);
    connect(manual,&QAction::triggered,this,[this]{
        QFile file(":/manual.md");
        if(!file.open(QIODevice::ReadOnly)){Notice::warning(this,"无法打开操作手册",file.errorString());return;}
        QDialog dialog(this);
        dialog.setWindowTitle("操作手册");
        auto layout=new QVBoxLayout(&dialog);
        auto search=new QLineEdit;
        search->setPlaceholderText("搜索手册全文，回车查找下一处");
        search->setClearButtonEnabled(true);
        layout->addWidget(search);
        auto split=new QSplitter;
        auto chapters=new QListWidget;
        auto view=new QTextBrowser;
        view->setMarkdown(QString::fromUtf8(file.readAll()));
        for(auto b=view->document()->begin();b.isValid();b=b.next()){
            if(b.blockFormat().headingLevel()!=2)continue;
            auto item=new QListWidgetItem(b.text(),chapters);
            item->setData(Qt::UserRole,b.position());
        }
        split->addWidget(chapters);
        split->addWidget(view);
        split->setSizes({230,630});
        split->setStretchFactor(1,1);
        layout->addWidget(split);
        auto footer=new QHBoxLayout;
        auto status=new QLabel("选择章节或搜索关键词");
        auto close=new QPushButton("关闭");
        close->setAutoDefault(false);
        footer->addWidget(status,1);
        footer->addWidget(close);
        layout->addLayout(footer);
        connect(close,&QPushButton::clicked,&dialog,&QDialog::accept);
        connect(chapters,&QListWidget::currentRowChanged,&dialog,[=](int index){
            if(index<0)return;
            auto cursor=view->textCursor();
            cursor.setPosition(chapters->item(index)->data(Qt::UserRole).toInt());
            view->setTextCursor(cursor);
            auto bar=view->verticalScrollBar();
            bar->setValue(bar->value()+view->cursorRect().top()-6);
            status->setText(chapters->item(index)->text());
        });
        connect(search,&QLineEdit::returnPressed,&dialog,[=]{
            auto term=search->text().trimmed();
            if(term.isEmpty())return;
            chapters->clearSelection();
            chapters->setCurrentRow(-1);
            if(!view->find(term)){
                view->moveCursor(QTextCursor::Start);
                if(!view->find(term)){status->setText("未找到，请换一个关键词");return;}
            }
            status->setText("已定位，按回车继续查找");
        });
        dialog.resize(QSize(900,660).boundedTo(screen()->availableGeometry().size()-QSize(50,100)));
        dialog.exec();
    });
}
