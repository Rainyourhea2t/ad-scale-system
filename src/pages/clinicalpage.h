#pragma once
#include "reports/clinicalreport.h"
#include <QtWidgets>

// The host owns the selected patient and task. Each visit reloads authorized database rows.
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
    QVBoxLayout *body=new QVBoxLayout(this);
    QHBoxLayout *head=new QHBoxLayout;
    int page;
    QString today=QDate::currentDate().toString(Qt::ISODate);
    static QLabel *text(QString s,QString role="hint"){
        auto l=new QLabel(s);l->setTextFormat(Qt::PlainText);l->setObjectName(role);l->setWordWrap(true);return l;
    }
    template<class Fn> void guard(Fn fn){
        try{fn();}catch(const QString &e){QMessageBox::warning(this,"操作未完成",e);}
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
        g->setEditTriggers(QAbstractItemView::NoEditTriggers);g->setShowGrid(false);
        return g;
    }
    void append(QTableWidget *g,QStringList values){
        int r=g->rowCount();g->insertRow(r);int col=0;
        for(auto s:values){
            auto item=new QTableWidgetItem(s);item->setToolTip(s);
            QString fg;
            if(s=="已归档" || s=="待归档")fg="#1b8a4b";
            else if(s=="填写中" || s=="待提交" || s=="未开始")fg="#2563a8";
            else if(s=="待审核" || s=="更正中")fg="#d97706";
            else if(s=="退回修改" || s=="逾期")fg="#d32f2f";
            if(!fg.isEmpty()){
                item->setForeground(QColor(fg));
                auto f=item->font();f.setBold(true);item->setFont(f);
            }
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
    void overview(){
        auto tasks=flow.list();auto plans=flow.plans();
        AdScale::PatientFilter f;f.hospitalId=session.site;
        auto people=records.findPatients(f);
        if(!people.ok())throw people.message;
        int waiting=0,editing=0,review=0,soon=0;
        QList<Task> queue;
        for(auto &t:tasks){
            if(t.state=="archived")continue;
            queue<<t;
            if(t.state!="open")++review;
            else if(state(t)=="未开始")++waiting;
            else ++editing;
        }
        auto limit=QDate::currentDate().addDays(7).toString(Qt::ISODate);
        for(auto &f:plans)if(f.outcome.isEmpty() && f.due<=limit)++soon;
        head->addWidget(text(today));
        action(head,"刷新",[this]{route(5);});
        if(Access::edit())action(head,"患者建档与评估",[this]{route(0);},"primary");
        auto metrics=new QHBoxLayout;metrics->setSpacing(1);body->addLayout(metrics);
        auto metric=[&](QString name,int n,int index,QString filter={},QString accent={}){
            auto b=action(metrics,name+"\n"+QString::number(n),[this,index,filter]{
                if(index==1 || index==7 || index==6){patient.clear();task.clear();}
                if(!filter.isEmpty())setProperty("filter",filter);
                route(index);
            },"metric");
            b->setMinimumHeight(66);
            if(!accent.isEmpty())b->setStyleSheet(QString("QPushButton#metric{border-bottom:3px solid %1;color:%1}").arg(accent));
        };
        metric("本院患者",people.data->size(),0);metric("有效量表",flow.history().size(),8,"all");
        metric("待评估",waiting,1,"waiting","#2563a8");metric("进行中",editing,1,"working","#2563a8");
        metric("待审 / 待归档",review,7,"review","#a86420");metric("近期随访",soon,6,"soon","#d32f2f");
        auto split=new QHBoxLayout;body->addLayout(split,1);
        auto left=new QVBoxLayout;split->addLayout(left,1);
        auto tabs=new QHBoxLayout;left->addLayout(tabs);
        tabs->addWidget(text("临床待办","name"));tabs->addStretch();
        auto filter=new QComboBox;filter->addItems({"全部待办","待审核","待归档","退回修改","填写中","未开始","待提交","更正中"});
        tabs->addWidget(filter);
        auto g=grid({"患者","访视日期","任务类型","进度","状态"});left->addWidget(g,1);
        for(auto &t:queue)append(g,{t.name,t.day.toString(Qt::ISODate),t.kind,QString("%1 / %2").arg(t.done()).arg(t.items.size()),state(t)});
        connect(filter,&QComboBox::currentTextChanged,this,[g](QString v){
            for(int r=0;r<g->rowCount();++r)g->setRowHidden(r,v!="全部待办" && g->item(r,4)->text()!=v);
        });
        connect(g,&QTableWidget::cellDoubleClicked,this,[this,queue](int r,int){auto t=queue.at(r);selectTask(t,t.state=="open"?1:7);});
        left->addWidget(text("双击待办进入对应任务。进行中含待提交及退回项，近期随访含逾期和未来七天。"));
        auto legend=new QLabel;
        legend->setTextFormat(Qt::RichText);
        legend->setWordWrap(true);
        legend->setText("<span style='color:#425e70'>状态色：</span>"
            "<span style='color:#1b8a4b'>■ 归档完成</span>　"
            "<span style='color:#2563a8'>■ 进行中</span>　"
            "<span style='color:#a86420'>■ 待审／更正</span>　"
            "<span style='color:#d32f2f'>■ 退回／逾期</span>");
        left->addWidget(legend);
        auto right=panel(split,330);right->addWidget(text("近期随访","name"));
        auto due=new QListWidget;right->addWidget(due,2);
        for(auto &f:plans)if(f.outcome.isEmpty() && f.due<=limit){
            auto w=new QListWidgetItem(f.due+"   "+f.name+"   "+(f.due<today?"逾期":f.owner),due);
            w->setData(Qt::UserRole,f.source);w->setData(Qt::UserRole+1,f.patient);
        }
        if(!due->count())due->addItem("七天内暂无预约");
        connect(due,&QListWidget::itemActivated,this,[this](auto w){
            if(w->data(Qt::UserRole).isValid()){task=w->data(Qt::UserRole).toString();patient=w->data(Qt::UserRole+1).toString();route(6);}
        });
        right->addWidget(text("最近操作","name"));
        auto recent=new QListWidget;recent->setWordWrap(true);recent->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);recent->addItems(flow.activity());right->addWidget(recent,3);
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
            flow.plan(key,date->date(),owner->text(),note->text());task=key;patient=flow.list({},key).first().patient;d.accept();
        });});
        if(d.exec())route(6);
    }
    void followups(QString mode){
        if(Access::edit())action(head,"预约随访",[this]{schedule();},"primary");
        auto filter=new QComboBox;filter->addItems({"全部随访","七天内及逾期","待到诊","已到诊","已取消"});head->insertWidget(2,filter);
        auto list=flow.plans();auto g=grid({"患者","预约日期","责任人","状态","备注"});body->addWidget(g,1);
        int focus=-1;
        for(auto &f:list){
            if(task==f.source || (focus<0 && patient==f.patient))focus=g->rowCount();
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
        if(mode=="soon")filter->setCurrentIndex(1);
        else if(!list.isEmpty() && (focus>=0 || patient.isEmpty()))g->selectRow(qMax(0,focus));
        if(!Access::edit())return;
        for(bool cancel:{false,true})action(actions,cancel?"取消随访":"调整日期",[=]{
            auto f=current();if(!f.outcome.isEmpty())throw QString("随访已处理");
            QDialog d(this);d.setWindowTitle(cancel?"取消随访":"调整日期");
            auto layout=new QFormLayout(&d);auto day=new QDateEdit(QDate::fromString(f.due,Qt::ISODate),&d);day->setCalendarPopup(true);
            if(!cancel)layout->addRow("日期",day);else day->hide();
            auto why=new QLineEdit;layout->addRow("原因",why);auto ok=new QPushButton("确认变更");layout->addRow(ok);
            connect(ok,&QPushButton::clicked,&d,&QDialog::accept);
            if(d.exec()){flow.revisePlan(f.id,day->date(),why->text(),cancel);route(6);}
        });
        actions->addStretch();
        action(actions,"到诊 / 打开随访任务",[=]{
            auto f=current();
            if(f.outcome=="取消")throw QString("随访已取消");
            if(f.visit.isEmpty() && QMessageBox::question(this,"确认到诊",f.name+" 已到诊，沿用来源量表组合创建今日任务？")!=QMessageBox::Yes)return;
            task=f.visit.isEmpty()?flow.arrive(f.id):f.visit;patient=f.patient;route(1);
        },"primary");
    }
    void review(QString mode){
        auto filter=new QComboBox;filter->addItems({"全部审核","待审核 / 待归档","已归档","退回 / 更正"});
        head->addWidget(filter);
        auto role=new QComboBox;role->addItems({"评估员 · 只读","审核医生 · 本地演示"});head->addWidget(role);
        if(Access::enforced){
            role->clear();role->addItem(Access::role());
            role->setEnabled(false);
            role->setVisible(false);
        }
        auto layout=new QHBoxLayout;body->addLayout(layout,1);
        auto g=grid({"患者","评估日期","类型","状态"});layout->addWidget(g,1);
        auto right=panel(layout,350);
        auto title=text("请选择任务","name");right->addWidget(title);
        auto items=new QComboBox;right->addWidget(items);
        auto view=action(right,"查看所选量表",[=]{
            auto group=flow.list({},task);if(group.isEmpty() || items->currentIndex()<0)return;
            auto t=group.first();t.state="readonly";
            editTask(this,records,flow,t,items->currentData().toString());
        });
        auto log=new QPlainTextEdit;log->setReadOnly(true);right->addWidget(log,1);
        auto note=new QPlainTextEdit;note->setPlaceholderText("填写审核意见或变更理由");note->setMaximumHeight(76);right->addWidget(note);
        auto actions=new QHBoxLayout;right->addLayout(actions);
        QList<Task> list;
        for(auto &t:flow.list())if(t.state!="open" || !t.focus.isEmpty()){
            list<<t;append(g,{t.name,t.day.toString(Qt::ISODate),t.kind,state(t)});
        }
        auto decide=[=](QString event){
            if(g->currentRow()<0)return;
            auto t=list.at(g->currentRow());
            if(Access::enforced?Access::role()!="审核医生":role->currentIndex()!=1)throw QString("请先选择本地审核医生身份");
            if(event=="archived" && QMessageBox::question(this,"确认归档",t.name+" 的整组结果将正式生效。继续？")!=QMessageBox::Yes)return;
            Flow doctor({Access::enforced?Access::login:"reviewer",session.site,true,true});
            doctor.decide(t,event,note->toPlainText(),items->currentData().toString());route(7);
        };
        auto pass=action(actions,"审核通过",[=]{decide("approved");},"primary");
        auto back=action(actions,"退回所选表",[=]{decide("returned");});
        auto archive=action(actions,"正式归档",[=]{decide("archived");},"primary");
        auto fix=action(actions,"授权更正所选表",[=]{decide("correction");});
        const bool canDecide=!(Access::enforced && Access::role()!="审核医生");
        if(!canDecide){
            note->setReadOnly(true);note->setPlaceholderText(Access::admin()?"审核操作需由本院审核医生执行":"审核归档需使用审核医生账号登录");
        }
        auto modify=action(actions,"返回任务修改",[this]{route(1);});
        auto report=action(right,"查看归档报告",[this]{route(10);});
        auto refresh=[=]{
            int n=g->currentRow();items->clear();log->clear();note->clear();
            for(auto b:{pass,back,archive,fix,modify,report,view})b->hide();
            title->setText("暂无匹配任务");if(n<0 || g->isRowHidden(n))return;
            auto t=list.at(n);task=t.id;patient=t.patient;
            title->setText(t.name+"   "+t.number+"    "+state(t));
            for(auto &i:t.items)items->addItem(i.input.scaleCode+"   "+ScaleCatalog::resolve(i.input.scaleCode)["title"].toString(),i.input.scaleCode);
            view->show();pass->setVisible(canDecide && t.state=="pending");back->setVisible(canDecide && t.state=="pending");
            archive->setVisible(canDecide && t.state=="approved");fix->setVisible(canDecide && t.state=="archived");
            modify->setVisible(t.state=="open");report->setVisible(t.state=="archived");
            guard([&]{log->setPlainText(flow.trail(t.id).join("\n\n"));});
        };
        connect(g,&QTableWidget::itemSelectionChanged,this,refresh);
        auto apply=[=](int index){
            int first=-1,focus=-1;
            for(int i=0;i<list.size();++i){
                const auto &t=list.at(i);
                bool show=!index || (index==1 && (t.state=="approved" || t.state=="pending")) ||
                    (index==2 && t.state=="archived") || (index==3 && t.state=="open");
                g->setRowHidden(i,!show);
                if(show && first<0)first=i;
                if(show && (task==t.id || (focus<0 && patient==t.patient)))focus=i;
            }
            g->setCurrentCell(focus<0?first:focus,0);refresh();
        };
        connect(filter,&QComboBox::currentIndexChanged,this,apply);
        if(mode=="review")filter->setCurrentIndex(1);else apply(0);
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
                if(!source.ok())return;
                patient=source.data->patientId;task=r.task;selectedId=r.id;edition=r.edition;route(8);
            });
            return;
        }
        auto pick=new QComboBox;pick->setMinimumWidth(205);head->addWidget(pick);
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
            action(head,"趋势分析",[this]{route(9);});
            action(head,"评估报告",[this]{route(10);},"primary");
            auto g=grid({"评估日期","量表","版本","评分摘要","归档版本","评分条件"});
            for(int col:{0,1,2,4,5})g->horizontalHeader()->setSectionResizeMode(col,QHeaderView::ResizeToContents);
            for(const auto &r:list)append(g,{r.date,r.code,r.version,Clinical::summary(r),r.edition?QString::number(r.edition):"历史",r.condition.isEmpty()?"未知":r.condition});
            body->addWidget(g,1);auto info=text({});body->addWidget(info);
            connect(g,&QTableWidget::itemSelectionChanged,this,[=]{
                if(g->currentRow()<0)return;
                auto r=list.at(g->currentRow());choose(r);
                info->setText(r.review+"    "+r.notes);
            });
            connect(g,&QTableWidget::cellDoubleClicked,this,[this]{route(10);});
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
                 QString title,QString filter,int report,Route callback):
        records(r),session(s),flow(s),patient(p),task(key),route(callback),page(index),selectedId(record),edition(ed),reportMode(report){
        body->setContentsMargins(22,18,22,16);body->setSpacing(14);body->addLayout(head);
        head->addWidget(text(title,"heading"));head->addStretch();
        guard([&]{
            switch(index){
            case 5:overview();break;
            case 6:followups(filter);break;
            case 7:review(filter);break;
            default:results(filter);break;
            }
        });
    }
};
