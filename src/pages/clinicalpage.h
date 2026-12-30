#pragma once
#include "pages/notice.h"
#include "workstationtheme.h"
#include "democases.h"
#include "reports/clinicalreport.h"
#include <QtWidgets>

// The host owns the selected patient and task. Each visit reloads authorized database rows.
struct ClinicalViewState {
    QString queueText,queueStatus,reviewText;
    int view=0,column=2,scroll=0,reviewTab=0,planFilter=0;
    Qt::SortOrder order=Qt::DescendingOrder;
};
class ClinicalPage final : public QWidget {
    using Task=AdScale::Task;
    using History=AdScale::History;
    using Flow=AdScale::Workflow;
    using Route=std::function<void(int)>;
    AdScale::IRecordService &records;
    AdScale::Session session;
    Flow flow;
    QString &patient,&task;
    Route route;
    ClinicalViewState &stateCache;
    QVBoxLayout *body=new QVBoxLayout(this);
    QHBoxLayout *head=new QHBoxLayout;
    int page;
    QHash<QString,QString> &opinions;
    QString today=QDate::currentDate().toString(Qt::ISODate);
    static QLabel *text(QString s,QString role="hint"){
        auto l=new QLabel(s);l->setTextFormat(Qt::PlainText);l->setObjectName(role);l->setWordWrap(true);return l;
    }
    template<class Fn> void guard(Fn fn){
        try{fn();}catch(const QString &e){Notice::warning(this,"操作未完成",e);}
    }
    QPushButton *action(QBoxLayout *at,QString title,std::function<void()> f,QString style={}){
        auto b=new QPushButton(title);b->setObjectName(style);at->addWidget(b);
        connect(b,&QPushButton::clicked,this,[this,f]{guard(f);});return b;
    }
    QTableWidget *grid(QStringList labels){
        auto g=new QTableWidget(0,labels.size());g->setHorizontalHeaderLabels(labels);
        g->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
        g->horizontalHeader()->setDefaultAlignment(Qt::AlignLeft|Qt::AlignVCenter);
        g->verticalHeader()->hide();g->verticalHeader()->setDefaultSectionSize(42);
        g->setSelectionBehavior(QAbstractItemView::SelectRows);g->setSelectionMode(QAbstractItemView::SingleSelection);
        const int statusColumn=labels.indexOf("状态");
        if(statusColumn>=0)g->setItemDelegateForColumn(statusColumn,new StatusDelegate(g));
        g->setEditTriggers(QAbstractItemView::NoEditTriggers);g->setShowGrid(false);
        return g;
    }
    void append(QTableWidget *g,QStringList values){
        int r=g->rowCount();g->insertRow(r);int col=0;
        for(auto s:values){
            auto item=new QTableWidgetItem(s);item->setToolTip(s);
            auto ink=statusInk(s);
            if(ink.isValid())item->setForeground(ink);
            g->setItem(r,col++,item);
        }
    }
    QVBoxLayout *panel(QHBoxLayout *layout,int width=315){
        auto box=new QFrame;box->setObjectName("panel");box->setFixedWidth(width);
        layout->addWidget(box);auto v=new QVBoxLayout(box);v->setContentsMargins(16,16,16,16);v->setSpacing(10);return v;
    }
    QString state(const Task &t){
        if(t.phase=="returned")return "退回修改";
        if(t.phase=="correction")return "更正中";
        if(t.state=="archived")return "已归档";
        if(t.state=="approved")return "待归档";
        if(t.state=="pending")return "待审核";
        if(t.done()==t.items.size())return "待提交";
        for(auto &i:t.items)if(i.rev)return "填写中";
        return "未开始";
    }
    void selectTask(const Task &t,int target){patient=t.patient;task=t.id;route(target);}
    class Completion final : public QTableWidgetItem {
        int done,total;
    public:
        Completion(int n,int size):QTableWidgetItem(QString("%1 / %2").arg(n).arg(size)),done(n),total(size){}
        bool operator<(const QTableWidgetItem &other)const override{
            const auto &rhs=static_cast<const Completion&>(other);
            return done*rhs.total<rhs.done*total;
        }
    };
    void overview(bool clinicalDemo,bool examples,std::function<void(bool)> changeScope){
        auto tasks=flow.list();auto plans=flow.plans();
        const auto latest=DemoCases::latestVisits(tasks);
        QList<Task> queue;
        QSet<QString> examplePatients;
        for(const auto &task:tasks){
            if(latest.contains(task.id))examplePatients.insert(task.patient);
            if(clinicalDemo || task.state!="archived")queue<<task;
        }
        const auto limit=QDate::currentDate().addDays(7).toString(Qt::ISODate);

        action(head,"刷新",[this]{route(5);});
        if(Access::edit())action(head,"＋ 新建评估",[this]{setProperty("filter","new");route(0);},"primary");
        auto panel=new QFrame;panel->setObjectName("panel");body->addWidget(panel,1);
        auto stack=new QVBoxLayout(panel);stack->setContentsMargins(0,0,0,0);stack->setSpacing(14);
        auto picker=clinicalDemo?DemoCases::scopePicker(examples):nullptr;
        if(picker){
            picker->setParent(panel);picker->hide();
            auto scope=new QTabBar;scope->setExpanding(false);scope->setDrawBase(false);
            scope->addTab(QString("示例病例  %1").arg(latest.size()));scope->addTab("全院数据");
            scope->setCurrentIndex(picker->currentIndex());stack->addWidget(scope);
            connect(scope,&QTabBar::currentChanged,picker,&QComboBox::setCurrentIndex);
            connect(picker,&QComboBox::currentIndexChanged,scope,&QTabBar::setCurrentIndex);
        }
        auto views=new QWidget(panel);
        auto tabs=new QHBoxLayout(views);tabs->setContentsMargins(0,0,0,0);stack->addWidget(views);
        views->setHidden(examples);
        auto group=new QButtonGroup(this);
        const bool doctor=Access::role()=="审核医生";
        auto belongs=[doctor](const Task &t,int view){
            if(view==0)return doctor?(t.state=="pending" || t.state=="approved"):t.state=="open";
            if(view==1)return t.phase=="returned";
            if(view==2)return t.state=="open" && t.done()==t.items.size();
            if(view==3)return t.state=="pending" || t.state=="approved";
            return view==5?t.state=="archived":t.state!="archived";
        };
        QStringList names{doctor?"待我审核":"待我处理","退回修改","待送审","审核与归档","全部待办"};
        if(clinicalDemo)names<<"已归档";
        for(int id=0;id<names.size();++id){
            if(doctor && id==3)continue;
            int n=0;for(const auto &t:queue)if(belongs(t,id))++n;
            auto b=new QPushButton(names[id]+"  "+QString::number(n));
            b->setAccessibleName(names[id]);
            b->setCheckable(true);b->setObjectName("view");group->addButton(b,id);tabs->addWidget(b);
        }
        group->button(0)->setChecked(true);tabs->addStretch();
        auto tools=new QHBoxLayout;stack->addLayout(tools);

        auto find=new QLineEdit;find->setPlaceholderText("搜索姓名或院内编号");find->setClearButtonEnabled(true);
        find->setMaximumWidth(285);tools->addWidget(find,1);
        auto filter=new QComboBox;filter->setAccessibleName("按任务状态筛选");
        tools->addStretch();tools->addWidget(filter);
        auto sortKey=new QComboBox;sortKey->addItems({"访视日期","院内编号","患者姓名","量表进度"});
        tools->addWidget(sortKey);
        auto reset=new QPushButton("重置筛选");reset->setObjectName("link");tools->addWidget(reset);
        QStringList columns{"患者","院内编号","访视日期","评估类型","量表进度","状态","操作"};
        auto g=grid(columns);
        g->setObjectName("workQueue");stack->addWidget(g,1);
        g->setSelectionBehavior(QAbstractItemView::SelectItems);
        g->verticalHeader()->setDefaultSectionSize(62);
        g->hideColumn(1);
        g->setItemDelegateForColumn(0,new IdentityDelegate(g));
        g->setItemDelegateForColumn(4,new ProgressDelegate(g));
        AdScale::PatientFilter pf;pf.hospitalId=session.site;
        QHash<QString,AdScale::Patient> people;
        auto result=records.findPatients(pf);
        if(result.ok())for(const auto &p:*result.data)people.insert(p.patientId,p);
        auto header=g->horizontalHeader();
        header->setMinimumSectionSize(106);
        header->setSectionResizeMode(2,QHeaderView::Fixed);header->resizeSection(2,144);
        auto enter=[this](const Task &t){
            if(t.state=="open" && Access::edit())
                setProperty("filter",t.done()==t.items.size()?"send":"entry");
            selectTask(t,t.state=="archived"?10:t.state=="open"?1:7);
        };
        const bool canEdit=Access::edit();
        for(int k=0;k<queue.size();++k){
            const auto &t=queue[k];auto status=state(t);
            QString verb=t.state=="archived"?"查看报告":t.state!="open"?(doctor?(t.state=="approved"?"去归档":"去审核"):"查看详情"):
                !canEdit?"查看详情":t.done()==t.items.size()?"核对送审":status=="退回修改"?"处理退回":status=="未开始"?"开始评估":"继续填写";
            append(g,{t.name,t.number,t.day.toString(Qt::ISODate),t.kind,
                QString("%1 / %2").arg(t.done()).arg(t.items.size()),status,verb});
            g->setItem(k,4,new Completion(t.done(),t.items.size()));
            auto p=people.value(t.patient);
            QStringList meta;
            if(p.sex!=AdScale::Sex::Unknown)meta<<(p.sex==AdScale::Sex::Male?"男":"女");
            if(p.birthDate.isValid() && p.birthDate<=t.day){
                int years=t.day.year()-p.birthDate.year();
                if(p.birthDate.addYears(years)>t.day)--years;
                meta<<QString::number(years)+"岁";
            }
            meta<<t.number;
            g->item(k,0)->setData(Qt::UserRole+3,meta.join(" · "));
            g->item(k,0)->setToolTip(t.name+"  "+meta.join(" · "));
            g->item(k,3)->setToolTip(t.kind);
            g->item(k,0)->setData(Qt::UserRole,k);
            g->item(k,0)->setData(Qt::UserRole+1,t.id);
            for(int column=0;column<6;++column)g->item(k,column)->setFlags(Qt::NoItemFlags);
            auto operation=g->item(k,6);
            operation->setForeground(QColor("#086961"));
            auto font=operation->font();font.setBold(true);operation->setFont(font);
        }
        g->setAccessibleDescription("患者资料和状态只读。请使用操作列处理任务。");
        g->setMouseTracking(true);
        connect(g,&QTableWidget::cellEntered,this,[g](int,int column){
            const bool clickable=column==6;
            g->viewport()->setCursor(clickable?Qt::PointingHandCursor:Qt::ArrowCursor);
        });
        connect(g,&QTableWidget::viewportEntered,this,[g]{g->viewport()->unsetCursor();});
        header->setSortIndicatorShown(true);
        header->setSectionsClickable(true);
        for(int col=0;col<6;++col)g->horizontalHeaderItem(col)->setToolTip("点击按此列排序");
        auto sort=[g,header](int column,Qt::SortOrder order){
            header->setSortIndicator(column,order);
            g->sortItems(column,order);
        };
        sort(2,Qt::DescendingOrder);
        connect(sortKey,&QComboBox::activated,this,[=](int i){
            const int col=QList<int>{2,1,0,4}.at(i);
            sort(col,header->sortIndicatorSection()==col && header->sortIndicatorOrder()==Qt::AscendingOrder?Qt::DescendingOrder:Qt::AscendingOrder);
        });
        connect(header,&QHeaderView::sortIndicatorChanged,this,[=](int col,Qt::SortOrder){
            sortKey->setCurrentIndex(QList<int>{2,1,0,4}.indexOf(col));
        });
        connect(header,&QHeaderView::sectionClicked,this,[=](int column){
            if(column==6)return;
            const bool ascending=header->sortIndicatorSection()==column && header->sortIndicatorOrder()==Qt::DescendingOrder;
            sort(column,ascending?Qt::AscendingOrder:Qt::DescendingOrder);
        });
        auto activate=[=](int row,int column){
            if(!g->isVisible() || row<0 || g->isRowHidden(row) || column!=6)return;
            const auto &task=queue.at(g->item(row,0)->data(Qt::UserRole).toInt());
            enter(task);
        };
        connect(g,&QTableWidget::cellClicked,this,activate);
        for(auto key:{Qt::Key_Return,Qt::Key_Enter}){
            auto shortcut=new QShortcut(QKeySequence(key),g);
            shortcut->setContext(Qt::WidgetShortcut);
            shortcut->setAutoRepeat(false);
            connect(shortcut,&QShortcut::activated,this,[=]{activate(g->currentRow(),g->currentColumn());});
        }
        auto empty=text("没有匹配任务。请调整状态或搜索条件。");
        empty->setAlignment(Qt::AlignCenter);stack->addWidget(empty,1);
        auto summary=text("");stack->addWidget(summary);
        auto inView=[=](const Task &task){
            return picker && picker->currentIndex()==0?latest.contains(task.id):belongs(task,group->checkedId());
        };
        auto apply=[=]{
            int count=0;auto key=find->text().trimmed();
            g->setUpdatesEnabled(false);
            for(int row=0;row<g->rowCount();++row){
                const auto &task=queue.at(g->item(row,0)->data(Qt::UserRole).toInt());
                const bool show=inView(task) && (filter->currentIndex()<=0 || filter->currentText()==g->item(row,5)->text())
                    && (task.name.contains(key,Qt::CaseInsensitive) || task.number.contains(key,Qt::CaseInsensitive));
                if(g->isRowHidden(row)==show)g->setRowHidden(row,!show);
                if(show)++count;
            }
            g->setUpdatesEnabled(true);
            g->setVisible(count>0);empty->setVisible(!count);
            summary->setText(QString("共 %1 项任务").arg(count));summary->setVisible(count>5);
            reset->setVisible(!key.isEmpty() || filter->currentIndex()>0 || header->sortIndicatorSection()!=2 ||
                header->sortIndicatorOrder()!=Qt::DescendingOrder || group->checkedId()!=0);
        };
        auto refreshStates=[=]{
            QSet<QString> states;
            for(const auto &task:queue)if(inView(task))states.insert(state(task));
            QSignalBlocker guard(filter);
            filter->clear();filter->addItem("全部状态");
            for(const auto &label:QStringList{"未开始","填写中","退回修改","更正中","待提交","待审核","待归档","已归档"})
                if(states.contains(label))filter->addItem(label);
            filter->setEnabled(filter->count()>1);
            apply();
        };
        connect(group,&QButtonGroup::idClicked,this,refreshStates);
        connect(find,&QLineEdit::textChanged,this,apply);
        connect(filter,&QComboBox::currentIndexChanged,this,apply);
        connect(g->model(),&QAbstractItemModel::layoutChanged,this,apply);
        connect(reset,&QPushButton::clicked,this,[=]{
            QSignalBlocker guard(find);find->clear();
            group->button(0)->setChecked(true);
            refreshStates();
            sort(2,Qt::DescendingOrder);
        });
        if(!examples && group->button(stateCache.view))group->button(stateCache.view)->setChecked(true);
        refreshStates();
        filter->setCurrentText(stateCache.queueStatus);
        find->setText(stateCache.queueText);
        sort(stateCache.column,stateCache.order);
        QTimer::singleShot(0,g,[this,g]{g->verticalScrollBar()->setValue(stateCache.scroll);});
        auto remember=[=]{
            stateCache.queueText=find->text();stateCache.queueStatus=filter->currentText();
            stateCache.view=group->checkedId();stateCache.column=header->sortIndicatorSection();
            stateCache.order=header->sortIndicatorOrder();stateCache.scroll=g->verticalScrollBar()->value();
        };
        connect(find,&QLineEdit::textChanged,this,remember);
        connect(group,&QButtonGroup::idClicked,this,remember);
        connect(filter,&QComboBox::currentIndexChanged,this,remember);
        connect(header,&QHeaderView::sortIndicatorChanged,this,remember);
        connect(reset,&QPushButton::clicked,this,remember);
        connect(g->verticalScrollBar(),&QScrollBar::valueChanged,this,[this](int v){stateCache.scroll=v;});
        auto foot=new QHBoxLayout;body->addLayout(foot);
        foot->addWidget(text("随访计划","sub"));
        auto late=text("");foot->addWidget(late);
        auto upcomingLabel=new QLabel;foot->addWidget(upcomingLabel);
        auto updateFollowups=[=](bool showExamples){
            int overdue=0,upcoming=0;
            for(const auto &f:plans)if(f.outcome.isEmpty() && f.due<=limit && (!showExamples || examplePatients.contains(f.patient))){
                if(f.due<today)++overdue;else ++upcoming;
            }
            late->setText(QString("逾期 %1 人次").arg(overdue));
            late->setStyleSheet(overdue?"color:#b42318":"");
            upcomingLabel->setText(QString("今天至未来七天 %1 人次").arg(upcoming));
        };
        updateFollowups(examples);
        if(picker)connect(picker,&QComboBox::currentIndexChanged,this,[=](int index){
            const bool showExamples=index==0;
            changeScope(showExamples);
            views->setHidden(showExamples);
            group->button(0)->setChecked(true);
            g->clearSelection();
            g->setCurrentCell(-1,-1);
            refreshStates();
            updateFollowups(showExamples);
            remember();
            g->scrollToTop();
        });
        action(foot,"查看计划",[this]{patient.clear();task.clear();setProperty("filter","soon");route(6);},"link");
        foot->addStretch();
        action(foot,"最近操作",[this]{
            QDialog d(this);d.setWindowTitle("最近操作");d.resize(540,420);
            auto layout=new QVBoxLayout(&d);auto list=new QListWidget;list->setWordWrap(true);
            list->addItems(flow.activity());layout->addWidget(list);d.exec();
        });
    }
    void schedule(){
        QDialog d(this);d.setWindowTitle("预约随访");d.resize(470,245);
        auto form=new QFormLayout(&d);auto source=new QComboBox;
        int preferred=-1;
        for(auto &t:flow.list())if(t.state=="archived"){
            if(t.patient==patient && preferred<0)preferred=source->count();
            source->addItem(t.name+"   "+t.number+"   "+t.day.toString(Qt::ISODate)+"   "+t.kind+"   "+t.id.left(6),t.id);
        }
        if(preferred>=0)source->setCurrentIndex(preferred);
        if(!source->count())throw QString("请先完成一项任务的审核归档");
        if(source->findData(task)>=0)source->setCurrentIndex(source->findData(task));
        auto date=new QDateEdit(QDate::currentDate().addMonths(3));date->setCalendarPopup(true);
        auto owner=new QLineEdit(session.actor=="local"?"评估员":session.actor),note=new QLineEdit;
        form->addRow("来源任务",source);form->addRow("预约日期",date);form->addRow("责任人",owner);form->addRow("备注",note);
        auto save=new QPushButton("保存预约");form->addRow(save);
        connect(save,&QPushButton::clicked,&d,[&]{guard([&]{
            auto key=source->currentData().toString();
            auto id=flow.plan(key,date->date(),owner->text(),note->text());
            setProperty("filter","plan:"+id);d.accept();
        });});
        if(d.exec()){stateCache.planFilter=0;Notice::toast(this,"随访已预约");route(6);}
    }
    void followups(QString mode){
        if(Access::edit())action(head,"预约随访",[this]{schedule();},"primary");
        auto filter=new QComboBox;filter->addItems({"全部随访","七天内及逾期","待到诊","已到诊","已取消"});head->insertWidget(2,filter);
        auto list=flow.plans();
        if(mode=="soon" && property("examplePlans").toBool()){
            QSet<QString> ids;
            auto visits=flow.list();auto latest=DemoCases::latestVisits(visits);
            for(const auto &v:visits)if(latest.contains(v.id))ids.insert(v.patient);
            list.removeIf([&](const auto &f){return !ids.contains(f.patient);});
            head->addWidget(text("示例病例"));
            action(head,"查看全院",[this]{route(6);},"link");
        }
        auto g=grid({"患者","预约日期","责任人","状态","备注"});body->addWidget(g,1);
        const bool direct=mode.startsWith("plan:");
        const QString planId=direct?mode.mid(5):QString();
        int focus=-1;
        for(auto &f:list){
            if(direct ? f.id==planId : (task==f.source || (focus<0 && patient==f.patient)))focus=g->rowCount();
            append(g,{f.name,f.due,f.owner,f.outcome.isEmpty()?(f.due<today?"逾期":"待到诊"):f.outcome,f.note});
        }
        connect(filter,&QComboBox::currentIndexChanged,this,[=](int i){
            int r=0;for(auto &f:list){
                bool show=!i || (i==1 && f.due<=QDate::currentDate().addDays(7).toString(Qt::ISODate) && f.outcome.isEmpty()) ||
                    (i==2 && f.outcome.isEmpty()) || (i==3 && f.outcome=="到诊") || (i==4 && f.outcome=="取消");
                g->setRowHidden(r++,!show);
            }
            g->clearSelection();g->setCurrentCell(-1,-1);
        });
        auto actions=new QHBoxLayout;body->addLayout(actions);
        auto current=[g,list]{
            int r=g->currentRow();if(r<0 || g->isRowHidden(r))throw QString("请先选择随访");
            return list.at(r);
        };
        connect(g,&QTableWidget::itemSelectionChanged,this,[=]{
            if(g->currentRow()<0)return;
            auto f=list.at(g->currentRow());patient=f.patient;task=f.source;
        });
        action(actions,"来源报告",[=]{auto f=current();patient=f.patient;task=f.source;route(10);});
        filter->setCurrentIndex(direct?0:mode=="soon"?1:stateCache.planFilter);
        stateCache.planFilter=filter->currentIndex();
        connect(filter,&QComboBox::currentIndexChanged,this,[this](int i){stateCache.planFilter=i;});
        if(direct && focus<0)body->addWidget(text("未找到该随访记录，请返回患者档案刷新后重试。"));
        else if(!list.isEmpty() && !g->isRowHidden(qMax(0,focus)) && (focus>=0 || patient.isEmpty())){
            g->selectRow(qMax(0,focus));
            g->scrollToItem(g->item(qMax(0,focus),0));
        }
        auto syncActions=[=]{
            const int r=g->currentRow();
            const bool selected=r>=0 && !g->isRowHidden(r) && g->selectionModel()->isRowSelected(r);
            for(int i=0;i<actions->count();++i)if(auto w=actions->itemAt(i)->widget()){
                const auto outcome=selected?list.at(r).outcome:QString();
                const auto rule=w->property("planRule").toString();
                bool allowed=selected && (rule.isEmpty() || outcome.isEmpty() || (rule=="arrive" && outcome=="到诊"));
                w->setEnabled(allowed);
                w->setToolTip(!selected?"请先选中一条随访记录":allowed?"":"随访已"+outcome+"，无法执行该操作");
                if(rule=="arrive")static_cast<QPushButton*>(w)->setText(outcome=="到诊"?"打开随访任务":"确认到诊");
            }
        };
        connect(g,&QTableWidget::itemSelectionChanged,this,syncActions);
        connect(filter,&QComboBox::currentIndexChanged,this,syncActions);
        if(!Access::edit()){syncActions();return;}
        for(bool cancel:{false,true})action(actions,cancel?"取消随访":"调整日期",[=]{
            auto f=current();if(!f.outcome.isEmpty())throw QString("随访已处理");
            QDialog d(this);d.setWindowTitle(cancel?"取消随访":"调整日期");
            auto layout=new QFormLayout(&d);auto day=new QDateEdit(QDate::fromString(f.due,Qt::ISODate),&d);day->setCalendarPopup(true);
            if(!cancel)layout->addRow("日期",day);else day->hide();
            auto why=new QLineEdit;layout->addRow("原因",why);auto ok=new QPushButton("确认变更");layout->addRow(ok);
            connect(ok,&QPushButton::clicked,&d,&QDialog::accept);
            if(d.exec()){
                flow.revisePlan(f.id,day->date(),why->text(),cancel);
                Notice::toast(this,cancel?"已取消随访":"随访日期已更新");
                setProperty("filter","plan:"+f.id);route(6);
            }
        })->setProperty("planRule","change");
        actions->addStretch();
        action(actions,"到诊 / 打开随访任务",[=]{
            auto f=current();
            if(f.outcome=="取消")throw QString("随访已取消");
            if(f.visit.isEmpty() && Notice::question(this,"确认到诊",f.name+" 已到诊，沿用来源量表组合创建今日任务？")!=QMessageBox::Yes)return;
            task=f.visit.isEmpty()?flow.arrive(f.id):f.visit;patient=f.patient;route(1);
        },"primary")->setProperty("planRule","arrive");
        syncActions();
    }
    void review(QString mode){
        auto filter=new QComboBox;filter->addItems({"全部审核","待审核 / 待归档","已归档","退回 / 更正"});
        auto tabs=new QTabBar;tabs->setExpanding(false);tabs->setDrawBase(false);
        for(int i:{1,2,3,0})tabs->addTab(filter->itemText(i));
        filter->setParent(this);filter->hide();body->addWidget(tabs);
        auto role=new QComboBox;role->addItems({"评估员 · 只读","审核医生 · 本地演示"});head->addWidget(role);
        if(Access::enforced){
            role->clear();role->addItem(Access::role());
            role->setEnabled(false);
            role->setVisible(false);
        }
        auto layout=new QHBoxLayout;body->addLayout(layout,1);
        auto left=new QVBoxLayout;layout->addLayout(left,4);
        auto find=new QLineEdit;find->setPlaceholderText("搜索姓名或院内编号");find->setClearButtonEnabled(true);left->addWidget(find);
        auto g=grid({"患者","评估日期","类型","状态"});left->addWidget(g,1);
        g->hideColumn(1);g->horizontalHeader()->hide();g->verticalHeader()->setDefaultSectionSize(64);
        g->setItemDelegateForColumn(0,new IdentityDelegate(g));
        g->horizontalHeader()->setMinimumSectionSize(82);
        g->horizontalHeader()->setSectionResizeMode(0,QHeaderView::Fixed);g->setColumnWidth(0,145);
        auto right=new QVBoxLayout;layout->addSpacing(20);layout->addLayout(right,6);right->setSpacing(12);
        auto identity=new QHBoxLayout;right->addLayout(identity);
        auto title=text("请选择任务","name");identity->addWidget(title,1);
        auto visit=text("");identity->addWidget(visit);
        auto reviewType=text("");right->addWidget(reviewType);
        right->addWidget(text("量表复核","sub"));
        auto context=text("");context->setMaximumHeight(56);right->addWidget(context);
        auto scores=grid({"量表","得分","操作"});scores->setObjectName("reviewScores");right->addWidget(scores,2);
        auto items=new QComboBox(this);items->hide();
        auto view=action(right,"查看所选量表",[=]{
            auto group=flow.list({},task);if(group.isEmpty() || items->currentIndex()<0)return;
            auto t=group.first();t.state="readonly";
            editTask(this,records,flow,t,items->currentData().toString());
        });
        view->hide();
        auto log=new QPlainTextEdit;log->setReadOnly(true);right->addWidget(log,1);log->hide();
        auto reviewBar=new QHBoxLayout;right->addLayout(reviewBar);
        auto caption=text("审核意见","sub");reviewBar->addWidget(caption,1);
        auto history=action(reviewBar,"审核记录",[=]{log->setVisible(log->isHidden());},"link");
        connect(history,&QPushButton::clicked,this,[=]{history->setText(log->isHidden()?"审核记录":"收起审核记录");});
        connect(scores,&QTableWidget::currentCellChanged,this,[=](int row,int,int,int){items->setCurrentIndex(row);});
        connect(scores,&QTableWidget::cellClicked,this,[=](int row,int col){
            if(col==2){items->setCurrentIndex(row);view->click();}
        });
        connect(scores,&QTableWidget::cellActivated,this,[=](int,int col){if(col!=2)view->click();});
        auto shortcut=new QShortcut(QKeySequence(Qt::Key_Return),scores);shortcut->setContext(Qt::WidgetShortcut);
        connect(shortcut,&QShortcut::activated,view,&QPushButton::click);
        auto note=new QPlainTextEdit;note->setObjectName("reviewNote");note->setPlaceholderText("按量表暂存意见，整组通过时汇总所有意见");note->setMaximumHeight(110);right->addWidget(note);
        auto indicate=[=]{
            int count=0;
            for(int i=0;i<scores->rowCount();++i){
                auto cell=scores->item(i,0);if(!cell)continue;
                const auto code=items->itemData(i).toString();
                if(code.isEmpty())continue;
                const bool written=!opinions.value(task+"/"+code).trimmed().isEmpty();
                if(written)++count;
                cell->setText(code+(written?"  · 已写":""));
            }
            caption->setText(items->currentIndex()<0?"审核意见":QString("审核意见 · %1    已写 %2 份").arg(items->currentData().toString()).arg(count));
        };
        auto updateOpinion=[=]{
            QSignalBlocker guard(note);
            const auto key=items->currentIndex()<0?QString():task+"/"+items->currentData().toString();
            indicate();
            note->setProperty("reviewKey",key);
            note->setPlainText(opinions.value(key));
            note->setEnabled(!key.isEmpty());
        };
        connect(items,&QComboBox::currentIndexChanged,this,updateOpinion);
        connect(note,&QPlainTextEdit::textChanged,this,[=]{
            auto key=note->property("reviewKey").toString();
            if(!key.isEmpty())opinions.insert(key,note->toPlainText());
            indicate();
        });
        auto actions=new QHBoxLayout;right->addLayout(actions);
        QList<Task> list;
        for(auto &t:flow.list())if(t.state!="open" || !t.focus.isEmpty()){
            list<<t;append(g,{t.name,t.day.toString(Qt::ISODate),t.kind,state(t)});
            g->item(list.size()-1,0)->setData(Qt::UserRole+3,t.number+" · "+t.day.toString("yyyy-MM-dd"));
        }
        if(task.isEmpty() && mode=="review"){
            for(const auto &t:list)if(t.state=="pending"){task=t.id;break;}
        }
        g->setObjectName("reviewList");find->setObjectName("reviewSearch");
        auto decide=[=](QString event){
            if(g->currentRow()<0)return;
            auto t=list.at(g->currentRow());
            if(Access::enforced?Access::role()!="审核医生":role->currentIndex()!=1)throw QString("请先选择本地审核医生身份");
            if(event=="archived" && Notice::question(this,"确认归档",t.name+" · "+t.number+" · "+t.day.toString(Qt::ISODate)+"\n整组 "+QString::number(t.items.size())+" 份量表将正式生效。继续？")!=QMessageBox::Yes)return;
            const auto code=items->currentData().toString();
            const bool group=event=="approved" || event=="archived";
            QString message=note->toPlainText().trimmed();
            if(group){
                QStringList notes;
                for(const auto &item:t.items){
                    auto scale=item.input.scaleCode;
                    auto value=opinions.value(t.id+"/"+scale).trimmed();
                    if(!value.isEmpty())notes<<scale+"  "+value;
                }
                message=notes.join("\n");
                if(notes.size()>1){
                    QDialog preview(this);preview.setWindowTitle("核对整组意见");preview.resize(500,355);
                    auto box=new QVBoxLayout(&preview);
                    box->addWidget(text(t.name+" · "+t.number+" · "+t.day.toString(Qt::ISODate),"name"));
                    box->addWidget(text(QString("本次将一并提交 %1 份量表意见").arg(notes.size())));
                    auto content=new QPlainTextEdit;content->setReadOnly(true);content->setPlainText(message);box->addWidget(content);
                    auto row=new QHBoxLayout;box->addLayout(row);row->addStretch();
                    action(row,"返回修改",[&]{preview.reject();});
                    action(row,"确认提交",[&]{preview.accept();},"primary");
                    if(!preview.exec())return;
                }
            }
            Flow doctor({Access::enforced?Access::login:"reviewer",session.site,true,true});
            doctor.decide(t,event,message,code);
            for(const auto &i:t.items)if(group || code==i.input.scaleCode)opinions.remove(t.id+"/"+i.input.scaleCode);
            const int current=g->currentRow();
            if(Access::enforced && event!="correction"){
                for(int offset=1;offset<list.size();++offset){
                    int next=(current+offset)%list.size();
                    if(!g->isRowHidden(next) && list[next].state==t.state){
                        task=list[next].id;patient=list[next].patient;break;
                    }
                }
            }
            Notice::toast(this,event=="approved"?"整组审核已通过":event=="archived"?"已正式归档":event=="returned"?"已退回所选量表":"已授权更正");
            setProperty("filter","continue");
            route(7);
        };
        actions->addStretch();
        auto back=action(actions,"退回所选表",[=]{decide("returned");});
        auto pass=action(actions,"整组审核通过",[=]{decide("approved");},"primary");
        auto archive=action(actions,"正式归档",[=]{decide("archived");},"primary");
        auto fix=action(actions,"授权更正所选表",[=]{decide("correction");});
        const bool canDecide=!(Access::enforced && Access::role()!="审核医生");
        if(!canDecide){
            note->setReadOnly(true);note->setPlaceholderText(Access::admin()?"审核操作需由本院审核医生执行":"审核归档需使用审核医生账号登录");
        }
        auto syncReview=[=]{
            const int row=g->currentRow();
            if(row<0 || row>=list.size())return;
            const auto &selected=list.at(row);
            const bool editable=canDecide && selected.state!="open" && items->currentIndex()>=0;
            note->setEnabled(editable);note->setVisible(editable);caption->setVisible(editable);
            if(editable){
                note->setPlaceholderText(selected.state=="archived"?"请输入所选量表的更正理由":
                    selected.state=="approved"?"可补充归档说明":"整组通过需至少一份意见，退回须填写当前量表意见");
            }
            const bool entered=!note->toPlainText().trimmed().isEmpty();
            for(auto b:{fix,back}){
                b->setEnabled(entered);
                b->setToolTip(entered?QString():"请先填写当前量表的意见或变更理由");
            }
            bool any=false;
            for(const auto &i:selected.items)if(!opinions.value(selected.id+"/"+i.input.scaleCode).trimmed().isEmpty()){any=true;break;}
            pass->setEnabled(any);pass->setToolTip(any?QString():"请先填写审核意见");
        };
        connect(note,&QPlainTextEdit::textChanged,this,syncReview);
        connect(items,&QComboBox::currentIndexChanged,this,syncReview);
        auto modify=action(actions,Access::edit()?"返回任务修改":"查看任务",[this]{route(1);});
        auto report=action(right,"查看归档报告",[this]{route(10);});
        auto refresh=[=]{
            int n=g->currentRow();scores->setRowCount(0);items->clear();log->clear();updateOpinion();history->setEnabled(false);note->hide();caption->hide();
            for(auto b:{pass,back,archive,fix,modify,report,view})b->hide();
            context->clear();visit->clear();reviewType->clear();title->setText("暂无匹配任务");
            if(n<0 || g->isRowHidden(n) || !g->selectionModel()->isRowSelected(n))return;
            auto t=list.at(n);task=t.id;patient=t.patient;
            title->setText(t.name+"   "+t.number);
            visit->setText("访视日期  "+t.day.toString(Qt::ISODate));
            reviewType->setText(t.kind+"  ·  "+state(t)+"  ·  共 "+QString::number(t.items.size())+" 份量表");
            for(const auto &i:t.items){
                const auto &in=i.input;
                items->addItem(in.scaleCode,in.scaleCode);
                QString score="—";
                History record;record.code=in.scaleCode;record.version=in.scaleVersion;record.answers=in.answers;
                for(const auto &dim:Clinical::dimensions(record)){
                    if(dim.second.contains("总分")){score=Clinical::value(record,dim.first);break;}
                    if(dim.first=="@ess")score=Clinical::value(record,dim.first)+" (计算)";
                }
                auto def=ScaleCatalog::resolve(in.scaleCode,in.scaleVersion);
                append(scores,{in.scaleCode,score,"查看明细"});
                scores->item(scores->rowCount()-1,1)->setToolTip(Clinical::summary(record));
                scores->item(scores->rowCount()-1,0)->setToolTip(def["title"].toString());
                scores->item(scores->rowCount()-1,2)->setForeground(QColor("#00776d"));
            }
            scores->setCurrentCell(0,0);history->setEnabled(true);indicate();
            QString details=t.condition.isEmpty()?QString():"评分条件  "+t.condition;
            if(!t.comment.isEmpty())details+=(t.state=="pending"?"    评估备注  ":"    最近意见  ")+t.comment;
            context->setText(details.trimmed());context->setToolTip(details.trimmed());
            note->setEnabled(canDecide && t.state!="open" && items->count()>0);
            pass->setVisible(canDecide && t.state=="pending");back->setVisible(canDecide && t.state=="pending");
            archive->setVisible(canDecide && t.state=="approved");fix->setVisible(canDecide && t.state=="archived");
            modify->setVisible(t.state=="open");report->setVisible(t.state=="archived");
            syncReview();
            guard([&]{log->setPlainText(flow.trail(t.id).join("\n\n"));});
        };
        connect(g,&QTableWidget::itemSelectionChanged,this,refresh);
        auto apply=[=](int index){
            QSignalBlocker guard(g);
            int first=-1,focus=-1;
            for(int i=0;i<list.size();++i){
                const auto &t=list.at(i);
                bool show=!index || (index==1 && (t.state=="approved" || t.state=="pending")) ||
                    (index==2 && t.state=="archived") || (index==3 && t.state=="open");
                const auto key=find->text().trimmed();
                show=show && (t.name.contains(key,Qt::CaseInsensitive) || t.number.contains(key,Qt::CaseInsensitive));
                g->setRowHidden(i,!show);
                if(show && first<0)first=i;
                if(show && (task==t.id || (focus<0 && patient==t.patient)))focus=i;
            }
            g->setCurrentCell(focus<0?first:focus,0);refresh();
        };
        connect(filter,&QComboBox::currentIndexChanged,this,apply);
        connect(find,&QLineEdit::textChanged,this,[=]{apply(filter->currentIndex());});
        connect(tabs,&QTabBar::currentChanged,this,[=](int i){filter->setCurrentIndex((i+1)%4);});
        const bool resume=mode=="continue" || mode=="review";
        const int tab=resume?stateCache.reviewTab:3;
        {
            QSignalBlocker blockFind(find),blockTabs(tabs),blockFilter(filter);
            if(resume)find->setText(stateCache.reviewText);
            tabs->setCurrentIndex(tab);
            filter->setCurrentIndex((tab+1)%4);
        }
        stateCache.reviewText=find->text();
        stateCache.reviewTab=tab;
        apply(filter->currentIndex());
        connect(find,&QLineEdit::textChanged,this,[this](QString key){stateCache.reviewText=key;});
        connect(tabs,&QTabBar::currentChanged,this,[this](int i){stateCache.reviewTab=i;});
        body->addWidget(text("退回与更正只解锁所选量表。归档按整组生效，旧版报告保留在历史评估中。"));
    }
    void results(QString mode){
        if(page==8 && mode=="all"){
            auto all=flow.history();
            auto g=grid({"患者","编号","日期","量表","版本","评分摘要"});
            for(auto &r:all)append(g,{r.person,r.number,r.date,r.code,r.version,Clinical::summary(r)});
            body->addWidget(g,1);
            body->addWidget(text("全院当前有效量表 · 双击进入患者历史，查看旧版归档。"));
            connect(g,&QTableWidget::cellDoubleClicked,this,[=](int i,int){
                const auto &r=all.at(i);
                auto source=records.getAssessment(r.id);
                if(!source.ok()){Notice::warning(this,"无法打开历史记录",source.message);return;}
                patient=source.data->patientId;task=r.task;selectedId=r.id;edition=r.edition;route(8);
            });
            return;
        }
        if(page==8)action(head,"全院记录",[this]{setProperty("filter","all");route(8);});
        auto pick=new QComboBox;pick->setMinimumWidth(170);head->addWidget(pick);
        AdScale::PatientFilter f;f.hospitalId=session.site;
        auto people=records.findPatients(f);if(!people.ok())throw people.message;
        for(auto &p:*people.data)pick->addItem(p.name+"   "+p.localPatientNo,p.patientId);
        if(!pick->count()){body->addWidget(text("请先选择有患者的机构。"));return;}
        pick->setCurrentIndex(qMax(0,pick->findData(patient)));patient=pick->currentData().toString();
        connect(pick,&QComboBox::currentIndexChanged,this,[=]{patient=pick->currentData().toString();task.clear();selectedId.clear();route(page);});
        auto list=flow.history(patient,page!=9);
        if(list.isEmpty()){body->addWidget(text("此患者暂无已生效记录，待审核结果不参与报告与趋势。","name"));body->addStretch();return;}
        int focus=0;
        for(int i=0;i<list.size();++i){
            auto &r=list[i];
            if((!selectedId.isEmpty() && r.id==selectedId && (page==9 || r.edition==edition)) ||
                (selectedId.isEmpty() && !task.isEmpty() && task==r.task)){focus=i;break;}
        }
        auto choose=[this](const History &r){task=r.task;selectedId=r.id;edition=r.edition;};
        choose(list.at(focus));
        if(page==8){
            auto trend=action(head,"趋势分析",[this]{route(9);});
            auto report=action(head,"评估报告",[this]{route(10);},"primary");
            auto g=grid({"评估日期","量表","版本","评分摘要","归档版本","评分条件"});
            for(int col:{0,1,2,4,5})g->horizontalHeader()->setSectionResizeMode(col,QHeaderView::ResizeToContents);
            for(const auto &r:list)append(g,{r.date,r.code,r.version,Clinical::summary(r),r.edition?QString::number(r.edition):"历史",r.condition.isEmpty()?"未知":r.condition});
            body->addWidget(g,1);auto info=text({});body->addWidget(info);
            connect(g,&QTableWidget::itemSelectionChanged,this,[=]{
                const bool selected=g->currentRow()>=0 && g->selectionModel()->isRowSelected(g->currentRow());
                trend->setEnabled(selected);report->setEnabled(selected);
                if(!selected){info->clear();return;}
                auto r=list.at(g->currentRow());choose(r);
                info->setText(r.review+"    "+r.notes);
            });
            connect(g,&QTableWidget::cellDoubleClicked,report,&QPushButton::click);
            g->selectRow(focus);return;
        }
        if(page==9){
            auto scales=new QComboBox;auto fields=new QComboBox;fields->setMaximumWidth(320);
            auto line=new QHBoxLayout;body->addLayout(line);
            for(const auto &r:list)if(scales->findText(r.code)<0)scales->addItem(r.code);
            scales->setCurrentText(list[focus].code);
            line->addWidget(text("量表"));line->addWidget(scales);line->addWidget(text("评分项 / 维度"));line->addWidget(fields);line->addStretch();
            action(head,"对比报告",[this]{route(10);});
            auto chart=new Clinical::Chart;body->addWidget(chart,3);
            auto g=grid({"评估日期","版本","评分条件","记录值","与上次差值","可比性"});body->addWidget(g,2);
            body->addWidget(text("按访视顺序排列，仅取当前有效版。条件未知、版本或条件不同及缺失处断线。单项分数不用于自动诊断。"));
            auto draw=[=]{
                chart->field=fields->currentData().toString();g->setRowCount(0);
                for(int i=0;i<chart->data.size();++i){
                    auto &r=chart->data.at(i);auto val=Clinical::value(r,chart->field);
                    QString diff="—",why="首次";
                    if(i){
                        auto &old=chart->data.at(i-1);
                        bool a=false,b=false;double delta=val.toDouble(&a)-Clinical::value(old,chart->field).toDouble(&b);
                        if(!a || !b)why="缺失";
                        else if(!Clinical::comparable(old,r))why="条件或版本不符";
                        else{why="可比";diff=QString::number(delta);}
                    }
                    append(g,{r.date,r.version,r.condition.isEmpty()?"未知":r.condition,val,diff,why});
                }
                chart->update();
            };
            auto update=[=]{
                QSignalBlocker guard(fields);fields->clear();chart->data.clear();
                for(auto i=list.crbegin();i!=list.crend();++i)if(i->code==scales->currentText()){
                    chart->data<<*i;
                    for(auto &dim:Clinical::dimensions(*i))if(fields->findData(dim.first)<0)fields->addItem(dim.second,dim.first);
                }
                if(!chart->data.isEmpty())choose(chart->data.last());
                draw();
            };
            connect(fields,&QComboBox::currentIndexChanged,this,draw);
            connect(scales,&QComboBox::currentIndexChanged,this,update);update();return;
        }
        auto kind=new QComboBox;kind->addItems({"单量表报告","综合评估报告","历史对比报告"});
        auto record=new QComboBox;
        for(const auto &r:list)record->addItem(r.date+"   "+r.code+"   "+(r.edition?"归档 "+QString::number(r.edition):"历史")+"   "+r.id.left(6));
        record->setCurrentIndex(focus);
        auto line=new QHBoxLayout;line->addWidget(kind);line->addWidget(record);line->addStretch();body->addLayout(line);
        auto doc=new QTextBrowser;doc->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);doc->setObjectName("clinicalDoc");doc->document()->setDocumentMargin(28);body->addWidget(doc,1);
        auto print=action(head,"打印预览",[=]{Clinical::output(this,doc->property("report").toString(),false);});
        auto pdf=action(head,"导出 PDF",[=]{Clinical::output(this,doc->property("report").toString(),true);},"primary");
        auto render=[=]{
            print->setEnabled(false);pdf->setEnabled(false);
            doc->setProperty("report",QString());doc->clear();
            auto at=list.at(record->currentIndex());choose(at);
            int type=kind->currentIndex();
            QList<History> output;
            if(!type)output<<at;
            if(type==1 && !at.task.isEmpty())for(auto &r:list)if(r.task==at.task && r.edition==at.edition)output<<r;
            if(type==2)for(auto &r:flow.history(patient))if(r.code==at.code)output<<r;
            if(type==2 && output.size()<2)output.clear();
            auto html=Clinical::document(output,type);
            print->setEnabled(!html.isEmpty());pdf->setEnabled(!html.isEmpty());doc->setProperty("report",html);
            if(html.isEmpty())doc->setPlainText(type==1?"历史记录缺少组合关联，请选择已归档任务。":"对比需要同量表至少两次有效评估。");
            else doc->setHtml(html);
        };
        connect(kind,&QComboBox::currentIndexChanged,this,[=]{guard(render);});
        connect(record,&QComboBox::currentIndexChanged,this,[=]{guard(render);});
        kind->setCurrentIndex(reportMode);render();
    }
    QString &selectedId;
    int &edition;
    int reportMode;
public:
    ClinicalPage(AdScale::IRecordService &r,AdScale::Session s,QString &p,QString &key,QString &record,int &ed,int index,
                 QString title,QString filter,int report,QHash<QString,QString> &drafts,
                 bool clinicalDemo,bool examples,std::function<void(bool)> changeScope,ClinicalViewState &cache,Route callback):
        records(r),session(s),flow(s),patient(p),task(key),route(callback),stateCache(cache),page(index),opinions(drafts),selectedId(record),edition(ed),reportMode(report){
        body->setContentsMargins(32,28,32,18);body->setSpacing(14);body->addLayout(head);
        head->addWidget(text(title,"heading"));head->addStretch();
        if(index>=8)action(head,"返回患者档案",[this]{route(0);});
        guard([&]{
            switch(index){
            case 5:overview(clinicalDemo,clinicalDemo && examples,changeScope);break;
            case 6:setProperty("examplePlans",clinicalDemo && examples);followups(filter);break;
            case 7:review(filter);break;
            default:results(filter);break;
            }
        });
    }
};
