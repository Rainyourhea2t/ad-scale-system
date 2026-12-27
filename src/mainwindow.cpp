#include "pages/research.h"
#include "storage/snapshots.h"
#include "pages/workstationtheme.h"
#include "mainwindow.h"
#include "pages/patientpage.h"
#include "pages/searchpage.h"
#include "storage/workflow.h"
#include <QtWidgets>
using namespace AdScale;
void editTask(QWidget*,IRecordService&,Workflow&,Task&,QString);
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
        QString fg;
        if(v=="已归档" || v=="待归档")fg="#1b8a4b";
        else if(v=="填写中" || v=="待提交" || v=="未开始")fg="#2563a8";
        else if(v=="待审核" || v=="更正中")fg="#d97706";
        else if(v=="退回修改" || v=="逾期")fg="#d32f2f";
        if(!fg.isEmpty()){
            i->setText("■ "+v);i->setForeground(QColor(fg));
            auto f=i->font();f.setBold(true);i->setFont(f);
        }
        t->setItem(r,c++,i);
    }
}
QString selected(QTableWidget *t){
    return t->currentRow()<0?QString():t->item(t->currentRow(),0)->data(Qt::UserRole).toString();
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
QStringList titles{"患者档案","评估任务","查询与统计","草稿管理","量表目录","医生工作台","随访管理","审核归档","历史评估","趋势分析","评估报告","科研数据中心","数据质量","医院与科室","用户与权限","操作审计","版本管理"};
QStringList navIcons{"▣","☑","⌕","✎","☰","⚕","♻","✓","◷","↗","▤","⚗","⚖","✚","⚿","▦","⚙"};
class Desk final:public QWidget {
    IRecordService &records;
    bool demo;
    QComboBox *site=new QComboBox;
    QStackedWidget *pages=new QStackedWidget;
    QButtonGroup *nav=new QButtonGroup(this);
    QLabel *feedback=label({},"foot"), *detail=label({},"name"), *info=label({},"hint"), *person=label({},"name");
    QLineEdit *keyword=new QLineEdit;
    QTableWidget *patients=table({"院内编号","姓名","性别","出生日期"});
    QTableWidget *tasks=table({"患者","访视日期","评估类型","完成","状态"});
    QListWidget *timeline=new QListWidget,*parts=new QListWidget;
    QPushButton *open=button("打开量表","primary"), *send=button("整组送审");
    QComboBox *scope=new QComboBox;
    SearchPage *search;
    QString patient,taskId;
    bool draft=false;
    ClinicalPage *clinical=nullptr;
    QString recordId,taskFilter;
    int edition=0;
    QLabel *reviewNote=textNote();
    static QLabel *textNote(){auto l=label({},"hint");l->setWordWrap(true);return l;}
    QList<Task> rows;
    struct NavGroup { QPushButton* header; QList<int> pages; bool open=true; };
    QList<NavGroup> navGroups;
    QLineEdit *navFind=nullptr;
    bool simpleShell=false;
    void applyNavFilter(){
        const QString key=navFind?navFind->text().trimmed():QString();
        for(auto &g:navGroups){
            bool any=false;
            for(int i:g.pages){auto b=nav->button(i);
                if(b && (key.isEmpty() || b->text().contains(key,Qt::CaseInsensitive))) any=true;}
            if(!key.isEmpty() && any) g.open=true;
            g.header->setVisible(!simpleShell && (key.isEmpty() || any));
            for(int i:g.pages) if(auto b=nav->button(i))
                b->setVisible(g.open && (key.isEmpty() || b->text().contains(key,Qt::CaseInsensitive)));
        }
    }
    Session session() const{return {Access::enforced?Access::login:"local",site->currentData().toString(),!demo};}
    Workflow workflow() const{return Workflow(session());}
    template<class F> void attempt(F fn){
        try{fn();}catch(const QString &error){QMessageBox::warning(this,"操作未完成",error);}
    }
    void sites(){
        QSignalBlocker guard(site);auto old=site->currentData();site->clear();
        auto result=records.listHospitals();
        if(result.ok())for(auto &h:*result.data)site->addItem(h.name,h.hospitalId);
        if(site->findData(old)>=0)site->setCurrentIndex(site->findData(old));
    }
    void showPatients(){
        PatientFilter f; f.hospitalId=session().site;
        auto result=records.findPatients(f);
        QSignalBlocker guard(patients);patients->setRowCount(0);
        int focus=0;auto key=keyword->text().trimmed();
        if(result.ok())for(auto &p:*result.data){
            if(!p.name.contains(key) && !p.localPatientNo.contains(key,Qt::CaseInsensitive)) continue;
            if(p.patientId==patient)focus=patients->rowCount();
            row(patients,{p.localPatientNo.isEmpty()?"—":p.localPatientNo,p.name,
                p.sex==Sex::Unknown?"未知":p.sex==Sex::Male?"男":"女",p.birthDate.isValid()?p.birthDate.toString(Qt::ISODate):"未知"},p.patientId);
        }
        if(patients->rowCount())patients->selectRow(focus);
        showPerson();
        feedback->setText(!result.ok()?result.message:patients->rowCount()?
            QString("本院患者   %1 人     ·     双击档案可编辑资料").arg(patients->rowCount()):
            QString("暂无患者档案     ·     点右上「＋ 新建患者」开始建档"));
    }
    void showPerson(){
        auto id=selected(patients);if(patient!=id)taskId.clear();patient=id;
        timeline->clear();detail->setText("未选择患者");info->clear();
        if(patient.isEmpty())return;
        auto p=records.getPatient(patient);if(!p.ok())return;
        detail->setText(p.data->name);
        info->setText(site->currentText()+"    "+p.data->localPatientNo);
        QMultiMap<QString,QPair<QString,QString>> events;
        AssessmentFilter f;f.patientId=patient;
        auto history=records.findAssessments(f);
        if(history.ok())for(auto &r:*history.data)
            events.insert(r.assessmentDate.toString(Qt::ISODate),{r.scaleCode+"   "+(r.status==AssessmentStatus::Draft?"历史草稿":"已提交"),"r"+r.assessmentId});
        if(!demo)attempt([&]{for(auto &t:workflow().list(patient))
            events.insert(t.day.toString(Qt::ISODate),{t.kind+"   "+status(t),"t"+t.id});});
        if(!demo)attempt([&]{for(auto &f:workflow().plans(patient))
            events.insert(f.due,{"随访 · "+(f.outcome.isEmpty()?"已预约":f.outcome),"f"+f.source});});
        auto it=events.end();
        while(it!=events.begin()){
            --it;
            auto w=new QListWidgetItem((it.key().isEmpty()?"日期未知":it.key())+"\n"+it.value().first,timeline);
            w->setData(Qt::UserRole,it.value().second);
        }
        if(!timeline->count())timeline->addItem("暂无评估记录");
    }
    void edit(bool create){
        if(session().site.isEmpty()){go(2);feedback->setText("暂无机构，请先导入包含医院的本地数据包");return;}
        if(!create && patient.isEmpty())return;
        auto id=editPatient(this,records,session().site,create?QString():patient);
        if(!id.isEmpty()){patient=id;keyword->clear();showPatients();}
    }
    void createTask(){
        if(patient.isEmpty()){QMessageBox::information(this,"选择患者","请先在患者档案选择一位患者");go(0);return;}
        auto p=records.getPatient(patient);if(!p.ok())return;
        QDialog d(this);d.setWindowTitle("创建评估任务");d.resize(590,650);
        auto layout=new QVBoxLayout(&d);layout->setContentsMargins(24,20,24,20);layout->setSpacing(12);
        layout->addWidget(label(p.data->name+"    "+p.data->localPatientNo+"   /   "+site->currentText(),"name"));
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
        if(d.exec()){QSignalBlocker guard(scope);scope->setCurrentIndex(0);go(1);}
    }
    void showTasks(){
        QSignalBlocker guard(tasks);
        tasks->setRowCount(0);rows.clear();int focus=0;
        attempt([&]{
            for(auto t:workflow().list(scope->currentIndex()==0?patient:QString())){
                if(draft && (t.state!="open" || status(t)=="未开始"))continue;
                if(taskFilter=="waiting" && status(t)!="未开始")continue;
                if(taskFilter=="working" && (status(t)=="未开始" || t.state!="open"))continue;
                if(taskId==t.id) focus=rows.size();
                rows<<t;
                row(tasks,{t.name+"  "+t.number,t.day.toString(Qt::ISODate),t.kind,
                    QString("%1 / %2").arg(t.done()).arg(t.items.size()),status(t)},t.id);
            }
        });
        if(!rows.isEmpty())tasks->selectRow(focus);
        showParts();
        feedback->setText(draft?(rows.isEmpty()?QString("暂无草稿     ·     在「评估任务」打开量表填写，停手 2 秒会自动暂存"):
            QString("未提交草稿 %1 项     ·     只显示填写中／待提交的任务，停手 2 秒自动暂存").arg(rows.size())):
            (rows.isEmpty()?QString("暂无评估任务     ·     回「患者档案」选中患者后点「创建评估任务」"):
            (taskFilter=="working"?"进行中    ":taskFilter=="waiting"?"待评估    ":"")+QString("共 %1 项任务     ·     待审核内容仅保存在本地，尚未发布到公共库").arg(rows.size())));
    }
    void showParts(){
        reviewNote->clear();parts->clear();open->setEnabled(false);send->setEnabled(false);person->setText("请选择任务");
        int r=tasks->currentRow();if(r<0 || r>=rows.size())return;
        const auto &t=rows.at(r);
        patient=t.patient;taskId=t.id;
        if(!t.focus.isEmpty())reviewNote->setText(status(t)+" · "+t.focus+"  "+t.comment);
        person->setWordWrap(true);
        person->setText(t.name+"   ·   "+t.kind);
        int next=-1;
        for(auto &i:t.items){
            if(!i.complete && next<0)next=parts->count();
            auto code=i.input.scaleCode;
            if(!Access::active(code,"1.0"))continue;
            auto item=new QListWidgetItem(code+"     "+(i.complete?"已完成":i.rev?"填写中":"未开始")+"\n"+
                ScaleCatalog::resolve(code)["title"].toString(),parts);
            item->setData(Qt::UserRole,code);
        }
        parts->setCurrentRow(qMax(0,next));open->setEnabled(true);
        open->setText(!Access::edit() || t.state!="open"?"查看量表":"打开量表");
        open->setToolTip(!Access::edit() || t.state!="open"?"只读查看左侧选中的量表内容":"打开左侧选中的量表进行录入");
        send->setVisible(Access::edit());
        send->setEnabled(Access::edit() && t.state=="open" && next<0);
        send->setToolTip(t.state!="open"?"当前任务已送审或已归档，无需重复送审":next>=0?"本组仍有未完成的量表，填完后再整组送审":"整组提交给审核医生复核");
    }
    QWidget *console=nullptr;
    bool permitted(int i){
        if(demo)return i==2;
        if(!Access::enforced)return i<11;
        if(Access::admin())return true;
        if(Access::role()=="科研员")return i==11;
        return i<11 && i!=2 && Access::clinical();
    }
    void go(int index,QString filter={},int report=0){
        if(!permitted(index))return;
        taskFilter=filter;
        if(index<8 || filter=="all")recordId.clear();
        sites();feedback->setText("正在加载「"+titles[index]+"」…");
        if(auto c=findChild<QLabel*>("crumb"))c->setText("   /   "+titles[index]);
        if(nav->button(index))nav->button(index)->setChecked(true);
        for(auto &g:navGroups) if(g.pages.contains(index)){g.open=true;break;}
        applyNavFilter();
        QApplication::processEvents();
        if(index>=11){
            feedback->setText(index==11?"研究范围按左侧机构多选及当前授权确定，导出时重新校验。":"管理员视图    /    全部机构");
            auto old=console;console=Research::page(index);pages->addWidget(console);pages->setCurrentWidget(console);
            if(old){pages->removeWidget(old);old->deleteLater();}
            return;
        }
        if(index>=5){
            auto old=clinical;
            clinical=new ClinicalPage(records,session(),patient,taskId,recordId,edition,index,titles[index],filter,report,[this,index](int dest){
                QString mode=clinical->property("filter").toString();
                if(dest==1){QSignalBlocker guard(scope);scope->setCurrentIndex(patient.isEmpty()?1:0);}
                go(dest,mode,dest==10?(index==9?2:(index==7 || index==6?1:0)):0);
            });
            pages->addWidget(clinical);pages->setCurrentWidget(clinical);
            if(old){pages->removeWidget(old);old->deleteLater();}
            feedback->setText(site->currentText()+"    /    "+titles[index]+"     ·     "+(index==7 && !Access::enforced?"本地身份切换仅用于课程演示":"仅显示本院数据"));
            return;
        }
        draft=index==3;
        if(index==1 || draft){
            if(patient.isEmpty()){QSignalBlocker guard(scope);scope->setCurrentIndex(1);}
            pages->widget(1)->findChild<QLabel*>("heading")->setText(titles[index]);
            showTasks();
        }
        if(index==0){
            if(pages->currentIndex()!=0){QSignalBlocker guard(keyword);keyword->clear();}
            showPatients();
        }
        if(index==2 && pages->currentIndex()==2)search->refresh();
        if(index==2)feedback->setText(demo?"演示模式为虚构数据，可查询和导出，不写入业务库":"查询范围包含各院历史记录，任务草稿与待审内容不参与交换");
        pages->setCurrentIndex(draft?1:index==4?3:index);
        if(index==2 && !demo)search->selectPatient(patient);
    }
public:
    Desk(IRecordService &r,IReportService &reports,bool isDemo):records(r),demo(isDemo){
        auto root=new QVBoxLayout(this);root->setContentsMargins(0,0,0,0);root->setSpacing(0);
        auto top=new QFrame;top->setObjectName("topbar");auto bar=new QHBoxLayout(top);
        bar->setContentsMargins(18,10,22,10);bar->setSpacing(18);
        simpleShell=demo || (Access::enforced && Access::role()=="科研员");
        auto collapse=button("导航","menu");bar->addWidget(collapse);
        collapse->setVisible(!simpleShell);
        bar->addWidget(label("AD   临床认知评估管理平台","brand"));
        auto crumb=label({},"crumb");bar->addWidget(crumb);bar->addStretch();
        sites();site->setMinimumWidth(184);site->setObjectName("site");
        bar->addWidget(site);bar->addWidget(label(demo?"只读演示":Access::enforced?Access::login+" · "+Access::role():"本地评估员","user"));
        root->addWidget(top);
        auto middle=new QHBoxLayout;middle->setSpacing(0);root->addLayout(middle,1);
        auto rail=new QFrame;rail->setFixedWidth(184);rail->setObjectName("rail");
        auto links=new QVBoxLayout(rail);links->setContentsMargins(10,20,10,16);
        links->setSpacing(5);
        navFind=new QLineEdit;navFind->setPlaceholderText("查找功能");navFind->setClearButtonEnabled(true);
        navFind->setToolTip("按名称筛选左侧功能菜单（不搜索患者）；按回车打开第一个匹配页");
        links->addWidget(navFind);navFind->setVisible(!simpleShell);
        const QStringList groupColors{"#14757b","#3264a8","#7b5296","#b5722a","#4a6273"};
        auto addGroup=[&](QString name){
            int gi=navGroups.size();
            auto header=button("");links->addWidget(header);
            NavGroup ng;
            ng.header=header;
            navGroups.append(ng);
            auto refresh=[=]{
                header->setText((navGroups[gi].open?"▾  ":"▸  ")+name);
                header->setStyleSheet(QString(
                    "QPushButton{text-align:left;padding:12px 12px 4px;border:none;background:transparent;"
                    "color:%1;font-size:12px;font-weight:600;}"
                    "QPushButton:hover{background:#f4f8f9;}").arg(groupColors[gi]));
            };
            refresh();
            connect(header,&QPushButton::clicked,this,[=]{navGroups[gi].open=!navGroups[gi].open;refresh();applyNavFilter();});
        };
        for(int i:{5,0,1,6,3,7,4,8,9,10,2,11,12,13,14,15,16}){
            if(!permitted(i))continue;
            if(i==5)addGroup("临床工作台");
            if(i==3)addGroup("量表评估中心");
            if(i==8)addGroup("临床结果与数据");
            if(i==11)addGroup("科研与质控");
            if(i==13)addGroup("系统管理");
            auto b=button(navIcons.value(i)+"  "+titles[i],"nav");b->setCheckable(true);links->addWidget(b);nav->addButton(b,i);
            b->setAccessibleName(titles[i]);
            const QString col=groupColors.at(qMax(0,qMin(navGroups.size()-1,groupColors.size()-1)));
            b->setStyleSheet(QString(
                "QPushButton#nav{text-align:left;padding:7px 14px;border:none;border-radius:5px;color:#213e50;}"
                "QPushButton#nav:hover{background:#f0f5f6;}"
                "QPushButton#nav:checked{margin-left:10px;margin-right:8px;background:%1;color:white;"
                "border-radius:5px;font-weight:600;}").arg(col));
            if(!navGroups.isEmpty())navGroups.last().pages.append(i);
        }
        connect(navFind,&QLineEdit::textChanged,this,[this]{applyNavFilter();});
        connect(navFind,&QLineEdit::returnPressed,this,[this]{
            for(int i=0;i<17;++i){auto b=nav->button(i);if(b && b->isVisible()){go(i);return;}}
        });
        applyNavFilter();
        links->addStretch();auto version=label("统一结果库   v1.0.0","hint");version->setVisible(!simpleShell);links->addWidget(version);
        auto scroll=new QScrollArea;scroll->setFrameShape(QFrame::NoFrame);scroll->setWidget(rail);
        scroll->setWidgetResizable(true);scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);scroll->setFixedWidth(186);
        middle->addWidget(scroll);middle->addWidget(pages,1);pages->setObjectName("workspacePages");
        connect(collapse,&QPushButton::clicked,this,[=]{scroll->setVisible(!scroll->isVisible());});
        connect(nav,&QButtonGroup::idClicked,this,[this,scroll](int i){
            scroll->ensureWidgetVisible(nav->button(i),0,18);
            go(i);
        });
        auto addPage=[&](int index,QTableWidget *grid,QWidget *filter,QPushButton *action){
            auto w=new QWidget;auto body=new QVBoxLayout(w);body->setContentsMargins(22,20,22,18);body->setSpacing(16);
            auto controls=new QHBoxLayout;controls->setSpacing(12);
            controls->addWidget(label(titles[index],"heading"));controls->addStretch();
            if(filter)controls->addWidget(filter);
            if(action)controls->addWidget(action);
            body->addLayout(controls);
            auto split=new QHBoxLayout;split->setSpacing(14);split->addWidget(grid,1);body->addLayout(split,1);
            pages->addWidget(w);
            auto panel=new QFrame;panel->setObjectName("panel");panel->setFixedWidth(276);
            auto right=new QVBoxLayout(panel);right->setSpacing(12);right->setContentsMargins(15,18,15,15);
            split->addWidget(panel);return right;
        };
        keyword->setPlaceholderText("按姓名或院内编号检索");keyword->setClearButtonEnabled(true);keyword->setFixedWidth(255);
        auto create=button("＋  新建患者","primary");
        auto right=addPage(0,patients,keyword,create);
        patients->horizontalHeader()->setDefaultAlignment(Qt::AlignLeft|Qt::AlignVCenter);
        tasks->horizontalHeader()->setDefaultAlignment(Qt::AlignLeft|Qt::AlignVCenter);
        auto modify=button("编辑资料"), start=button("创建评估任务","primary");
        patients->setObjectName("patientTable");
        right->addWidget(label("患者详情","hint"));right->addWidget(detail);right->addWidget(info);
        right->addWidget(modify);right->addWidget(start);
        for(auto b:{create,modify,start})b->setVisible(Access::edit());
        auto past=button("查看历史与报告");right->addWidget(past);
        past->setToolTip("先选中左侧一位患者，再查看其历史评估与报告");
        connect(past,&QPushButton::clicked,this,[this]{if(!patient.isEmpty())go(8);});
        right->addSpacing(6);
        right->addWidget(label("评估时间轴","sub"));right->addWidget(timeline,1);
        detail->setWordWrap(true);info->setWordWrap(true);
        connect(keyword,&QLineEdit::textChanged,this,[this]{showPatients();});
        connect(patients,&QTableWidget::itemSelectionChanged,this,[this]{showPerson();});
        connect(patients,&QTableWidget::cellDoubleClicked,this,[this]{edit(false);});
        connect(create,&QPushButton::clicked,this,[this]{edit(true);});
        connect(modify,&QPushButton::clicked,this,[this]{edit(false);});
        connect(start,&QPushButton::clicked,this,[this]{attempt([this]{createTask();});});
        connect(timeline,&QListWidget::itemActivated,this,[this](QListWidgetItem *w){
            auto ref=w->data(Qt::UserRole).toString();
            if(ref.startsWith("f")){taskId=ref.mid(1);go(6);return;}
            if(ref.startsWith("t")){taskId=ref.mid(1);QSignalBlocker guard(scope);scope->setCurrentIndex(0);go(1);}
            if(ref.startsWith("r")){
                auto result=records.getAssessment(ref.mid(1));
                if(result.ok()) viewRecord(this,records,*result.data);
                showPerson();
            }
        });
        scope->addItems({"当前患者","全院患者"});
        scope->setToolTip("只切换本页任务列表范围：当前患者便于核对单人任务，全院患者便于总览任务");
        auto all=button("返回患者档案");
        auto sheet=addPage(1,tasks,scope,all);
        tasks->horizontalHeader()->setSectionResizeMode(0,QHeaderView::Stretch);
        sheet->addWidget(label("任务内量表","hint"));sheet->addWidget(person);sheet->addWidget(reviewNote);sheet->addWidget(parts,1);
        sheet->addWidget(open);sheet->addWidget(send);
        connect(all,&QPushButton::clicked,this,[this]{QSignalBlocker guard(keyword);keyword->clear();go(0);});
        connect(scope,&QComboBox::currentIndexChanged,this,[this]{showTasks();});
        connect(tasks,&QTableWidget::itemSelectionChanged,this,[this]{showParts();});
        connect(open,&QPushButton::clicked,this,[this]{
            if(!parts->currentItem())return;
            auto task=rows.at(tasks->currentRow());auto svc=workflow();
            if(!Access::edit())task.state="readonly";
            editTask(this,records,svc,task,parts->currentItem()->data(Qt::UserRole).toString());
            showTasks();
        });
        connect(parts,&QListWidget::itemActivated,open,&QPushButton::click);
        connect(tasks,&QTableWidget::cellDoubleClicked,open,&QPushButton::click);
        connect(send,&QPushButton::clicked,this,[this]{
            auto t=rows.at(tasks->currentRow());
            QDialog d(this);d.setWindowTitle("整组送审");d.setMinimumWidth(440);
            auto form=new QFormLayout(&d);
            auto condition=new QLineEdit(t.condition.isEmpty()?"常规":t.condition);
            auto note=new QPlainTextEdit;note->setPlaceholderText("评估过程及需要复核的事项");
            auto reason=new QLineEdit(&d);
            form->addRow("患者",label(t.name+" · "+t.number));form->addRow("评分条件",condition);form->addRow("评估备注",note);
            if(!t.focus.isEmpty())form->addRow("修改原因",reason);else reason->hide();
            auto ok=button("确认送审","primary");form->addRow(ok);
            connect(ok,&QPushButton::clicked,&d,[&]{attempt([&]{workflow().submit(t,note->toPlainText(),condition->text(),reason->text());d.accept();});});
            if(d.exec())go(7);
        });
        search=new SearchPage(pages,&records,&reports,demo);pages->addWidget(search);

        auto scales=table({"量表编码","名称","版本","基础字段","含补录字段"});
        auto note=addPage(4,scales,nullptr,nullptr);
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
        connect(site,&QComboBox::currentIndexChanged,this,[this]{patient.clear();taskId.clear();keyword->clear();go(demo?2:Access::role()=="科研员"?11:5);});
        connect(pages,&QStackedWidget::currentChanged,this,[this](int i){if(i==2)search->refresh();});
        if(!demo && Access::clinical())showPatients();
        go(demo?2:Access::role()=="科研员"?11:5);
    }
};
}
MainWindow::MainWindow(QWidget *parent,IRecordService *records,bool demo):QMainWindow(parent){
    setWindowTitle("AD 临床认知评估管理平台");
    resize(QSize(1390,850).boundedTo(screen()->availableGeometry().size()-QSize(20,60)));
    if(!records)return;
    reports_.emplace(*records);
    setStyleSheet(workstationTheme());
    setCentralWidget(new Desk(*records,*reports_,demo));
    if(!demo && Access::enforced && Access::admin()){
        auto tools=menuBar()->addMenu("数据维护");
        tools->addAction("立即备份",this,[this]{
            try{
                auto name=Snapshots::save();
                QMessageBox::information(this,"备份成功","完整性检查通过。备份包含账号及患者数据，请妥善保管。\n"+Snapshots::directory()+"/"+name);
            }catch(const QString &e){QMessageBox::warning(this,"备份失败",e);}
        });
        tools->addAction("恢复备份…",this,[this]{
            try{
                auto names=Snapshots::names();
                if(names.isEmpty())throw QString("当前库还没有备份。");
                QStringList labels;
                for(auto name:names)labels<<name.left(22)+(name.contains("-before-")?" 恢复前自动备份 ":" 手动备份 ")+name.right(15);
                bool ok=false;
                auto selected=QInputDialog::getItem(this,"恢复备份","选择本库备份（年月日-时分秒-毫秒）",labels,0,false,&ok);
                if(!ok || QMessageBox::question(this,"确认恢复","将先备份当前库，再回退全部数据、账号及权限。恢复后需要使用备份中的账号重新登录。继续？",
                    QMessageBox::Yes|QMessageBox::No,QMessageBox::No)!=QMessageBox::Yes)return;
                Snapshots::restore(names.at(labels.indexOf(selected)));
                QMessageBox::information(this,"恢复完成","已保留恢复前的备份。请重新登录。");
                QCoreApplication::exit(42);
            }catch(const QString &e){QMessageBox::warning(this,"恢复提示",e);}
        });
    }
    auto manual=menuBar()->addAction("操作手册");
    manual->setShortcut(QKeySequence::HelpContents);
    connect(manual,&QAction::triggered,this,[this]{
        QFile file(":/manual.md");
        if(!file.open(QIODevice::ReadOnly))return;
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
