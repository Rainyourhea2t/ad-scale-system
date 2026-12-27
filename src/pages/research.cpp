#include "research.h"
#include "storage/snapshots.h"
#include <QtWidgets>
#include <QPasswordDigestor>
#include <QTemporaryDir>
#include <stdexcept>
namespace Research {
using namespace Access;
namespace {
bool demoSession=false;
QStringList roles{"评估员","审核医生","科研员","管理员"};
QByteArray derive(QString password,QByteArray salt){
    return QPasswordDigestor::deriveKeyPbkdf2(QCryptographicHash::Sha256,password.toUtf8(),salt,210000,32);
}
void account(QString id,QString name,QString password,QString r,QString site,QString department={}){
    check(admin() && roles.contains(r));
    if(id.trimmed().isEmpty() || name.trimmed().isEmpty() || password.size()<10)throw QString("请填写账号、姓名及至少 10 位密码");
    QByteArray salt=QUuid::createUuid().toRfc4122();
    auto key=derive(password,salt);
    if(key.size()!=32)throw QString("无法生成密码校验值");
    run("INSERT INTO accounts(login,display,role,site,department,salt,verifier) VALUES(?,?,?,?,?,?,?)",
        {id.trimmed(),name.trimmed(),r,site,department.isEmpty()?QString():department,salt,key});
    audit(id,"创建账号",{},r+" / "+site);
}
void registerVersions(){
    for(auto code:ScaleCatalog::codes()){
        auto d=ScaleCatalog::resolve(code);
        d["fields"]=entryFields(code,d["fields"].toArray());
        auto fingerprint=QString::fromLatin1(QCryptographicHash::hash(QJsonDocument(d).toJson(QJsonDocument::Compact),QCryptographicHash::Sha256).toHex());
        run("INSERT OR IGNORE INTO catalog_versions(code,version,digest) VALUES(?,?,?)",{code,d["scaleVersion"].toString(),fingerprint});
        auto q=run("SELECT digest FROM catalog_versions WHERE code=? AND version=?",{code,d["scaleVersion"].toString()});
        if(!q.next() || q.value(0)!=fingerprint)throw QString("同版本定义发生变化，请核对版本 ")+code;
    }
}
QJsonObject validAnswers(const QString& code) {
    const auto fields=ScaleCatalog::resolve(code).value("fields").toArray();
    QJsonObject result;
    for (const auto& item:fields) {
        const auto field=item.toObject(); const auto id=field.value("id").toString();
        const auto type=field.value("type").toString();
        bool applicable=true;
        for (const auto& c:field.value("applicableWhen").toArray()) {
            const auto condition=c.toObject();
            applicable=applicable && condition.value("values").toArray().contains(result.value(condition.value("field").toString()));
        }
        QJsonValue value;
        if (applicable && field.value("required").toBool()) {
            if(type=="number") value=field.value("minimum");
            else if(type=="time") value="09:00";
            else if(type=="date") value="2026-01-01";
            else if(type=="choice") value=field.value("options").toArray().first();
            else if(type=="multiChoice") value=QJsonArray{field.value("options").toArray().first()};
            else value=id=="P02"?QString(18, QChar('0')):QStringLiteral("测试填写者");
        }
        result.insert(id,value);
    }
    if(code=="EHI")for(int i=1;i<=10;++i)result[QString("F11.%1.R").arg(i)]=2;
    if(code=="BNT")result["S01"]=0;
    return result;
}
bool signIn(QString id,QString password){
    login.clear();
    enforced=true;
    auto q=run("SELECT salt,verifier FROM accounts WHERE login=? AND enabled=1",{id});
    if(!q.next() || derive(password,q.value(0).toByteArray())!=q.value(1).toByteArray()){
        audit(id,"登录失败");return false;
    }
    login=id;audit(id,"登录");return true;
}
}
void seed(IRecordService &records){
    QStringList names{"星禾康宁医院","澄川康复医院","云岚记忆中心","青屿教学医院","锦溪研究医院"};
    auto codes=ScaleCatalog::codes();
    if(codes.size()!=21)throw QString("量表目录不完整");
    QMap<QString,QJsonObject> values;
    for(auto code:codes)values[code]=validAnswers(code);
    for(int s=0;s<5;++s){
        auto site=QString("SIM-%1").arg(s+1);
        run("INSERT INTO hospitals VALUES(?,?)",{site,names[s]});
        for(int n=0;n<2;++n)run("INSERT INTO departments VALUES(?,?,?)",{site+QString::number(n),site,n?"记忆门诊":"神经内科"});
        QStringList prefixes{"entry","review","study","admin"};
        for(int k=0;k<4;++k)account(prefixes[k]+QString::number(s+1),QString("演示人员 %1").arg(s*4+k+1),"CourseDemo!26",roles[k],site,site+QString::number(k%2));
        Workflow entry({"entry"+QString::number(s+1),site,true}),doctor({"review"+QString::number(s+1),site,true,true});
        for(int i=0;i<40;++i){
            int n=s*40+i;
            auto no=QString("%1").arg(i+1,4,10,QChar('0'));
            auto person=records.savePatient({{},site,no,QString("虚构患者 %1").arg(n+1),i%2?Sex::Female:Sex::Male,QDate(1942+n%34,n%12+1,1+n%25)});
            if(!person.ok())throw person.message;
            for(int v=0;v<3;++v){
                auto day=QDate::currentDate().addDays(-729+v*330+i);
                QStringList group{"ESS","FAQ",codes[(n+v*7)%codes.size()]};
                int offset=n+v*7;
                group.removeDuplicates();
                while(group.size()<(v==1?4:3)){
                    group<<codes[++offset%codes.size()];group.removeDuplicates();
                }
                auto id=entry.create(person.data->patientId,v?"定期随访":"首次评估",day,group,i==0 && !v?"演示组合":QString());
                if(v==2 && i==0)continue;
                auto t=entry.list({},id).first();
                for(auto &part:t.items){
                    auto code=part.input.scaleCode;
                    auto answers=values[code];
                    if(code=="ESS" || code=="FAQ"){
                        int total=0;
                        for(int j=1;j<=(code=="ESS"?8:10);++j){
                            int score=(n+j+v)%3;
                            if(j<3)score=v;
                            answers[QString::number(j)]=score;total+=score;
                        }
                        if(code=="ESS"){
                            auto scored=ScoreEngine::evaluate(code,part.input.scaleVersion,answers);
                            if(!scored || *scored!=total)throw QString("ESS 仿真校验失败");
                            total=*scored;
                        }
                        answers["S01"]=total;
                    }
                    if(v==2 && i==1){part.input.answers={{"1",0}};entry.save(id,part,false);break;}
                    part.input.answers=answers;
                    try{entry.save(id,part,true);}catch(QString err){throw code+" "+err;}
                }
                if(v==2 && i==1)continue;
                entry.submit(t,"虚构样例 · 纸表分项复核",v==1 && i%11==0?"辅助作答":"常规");
                if(v==2 && i==2)continue;
                if(v==2 && i==3){
                    doctor.decide(entry.list({},id).first(),"returned","复核第 2 项","ESS");continue;
                }
                doctor.decide(entry.list({},id).first(),"approved","分项已核对");
                if(v==2 && i==4)continue;
                doctor.decide(entry.list({},id).first(),"archived","");
                if(v==1 && i<10)entry.plan(id,QDate::currentDate().addDays(i-2),"entry"+QString::number(s+1),"定期复测");
            }
        }
    }
    run("INSERT INTO site_grants VALUES('study1','SIM-2',?)",{QDate::currentDate().addYears(1).toString(Qt::ISODate)});
}
namespace {
void guard(QWidget *w,std::function<void()> fn){
    try{fn();}catch(const QString &err){QMessageBox::warning(w,"操作未完成",err);}
}
}
bool confirmOperator(const QString &password){
    auto q=run("SELECT salt,verifier FROM accounts WHERE login=? AND enabled=1",{login});
    return q.next() && derive(password,q.value(0).toByteArray())==q.value(1).toByteArray();
}
bool isDemoSession(){return demoSession;}
bool authenticate(bool clinic,bool trial){
    demoSession=clinic;
    registerVersions();
    bool initial=!run("SELECT 1 FROM accounts").next();
    QDialog d;
    d.setWindowTitle("AD 临床认知评估管理平台");
    d.setMinimumWidth(430);
    d.setStyleSheet("QDialog{background:#f4f8fa} QLabel{color:#163f53} QLineEdit,QPushButton{padding:8px} QPushButton{color:white;background:#14757b;border:none}");
    auto layout=new QFormLayout(&d);layout->setSpacing(14);layout->setContentsMargins(32,28,32,28);
    layout->addRow(new QLabel(initial?"<h2>建立首个管理员</h2>":"<h2>临床工作台登录</h2>"));
    auto id=new QLineEdit;auto secret=new QLineEdit;
    secret->setEchoMode(QLineEdit::Password);
    layout->addRow("账号",id);layout->addRow("密码",secret);
    if(initial)secret->setPlaceholderText("至少 10 位");
    if(clinic){
        layout->addRow(new QLabel("虚构演示 · 机构编号 1 至 5\n评估 entry1    审核 review1    科研 study1    管理 admin1\n演示密码 CourseDemo!26"));
        if(trial)layout->addRow(new QLabel("临时体验 · 正常退出后清理本次数据，另存的导出文件会保留。"));
        id->setText(trial?"entry1":"admin1");secret->setText("CourseDemo!26");
    }
    auto enter=new QPushButton(initial?"创建管理员并登录":"登录");layout->addRow(enter);
    QObject::connect(enter,&QPushButton::clicked,&d,[&]{guard(&d,[&]{
        if(initial){
            mutate([&]{
                if(run("SELECT 1 FROM accounts").next())throw QString("已有管理员，请重启");
                if(!run("SELECT 1 FROM hospitals").next())run("INSERT INTO hospitals VALUES('LOCAL','本地机构')");
                auto q=run("SELECT hospitalId FROM hospitals ORDER BY hospitalId LIMIT 1");q.next();
                account(id->text(),"初始管理员",secret->text(),"管理员",q.value(0).toString());
            });
            initial=false;
        }
        if(!signIn(id->text().trimmed(),secret->text()))throw QString("账号或密码不正确，或账号已停用");
        d.accept();
    });});
#ifdef AD_WORKSTATION_TESTS
    if(clinic && qEnvironmentVariableIsSet("AD_DEMO_SMOKE"))return signIn(qEnvironmentVariable("AD_DEMO_USER","admin1"),"CourseDemo!26");
#endif
    return d.exec()==QDialog::Accepted;
}
namespace {
using Matrix=QList<QStringList>;
struct Filters{
    QStringList sites,codes;
    QDate start,end;
    QString sex;
    int low=0,high=120;
};
QStringList fields{"机构编码","研究编号","评估年月","性别","年龄组","量表","版本","分值","取值状态","评分项"};
Matrix queryStudy(const Filters &f){
    check(admin() || role()=="科研员");
    if(f.start>f.end || f.low>f.high)throw QString("请检查日期与年龄范围");
    auto permitted=sites();
    if(f.sites.isEmpty() || f.codes.isEmpty())throw QString("至少选择一个机构和一套量表");
    for(auto &site:f.sites)check(permitted.contains(site));
    Matrix out;
    for(auto &site:f.sites){
        auto q=run("SELECT k.token,a.assessmentDate,p.sex,p.birthDate,a.scaleCode,a.scaleVersion,a.answers FROM assessments a "
            "JOIN patients p ON p.patientId=a.patientId JOIN study_keys k ON k.patient=p.patientId "
            "JOIN unified_history h ON h.assessment=a.assessmentId AND h.active=1 "
            "WHERE a.hospitalId=? AND a.status='Submitted' AND a.assessmentDate BETWEEN ? AND ? ORDER BY a.assessmentDate DESC",
            {site,f.start.toString(Qt::ISODate),f.end.toString(Qt::ISODate)});
        while(q.next()){
            auto str=[&](int i){return q.value(i).toString();};
            if(!f.codes.contains(str(4)))continue;
            QString sex=str(2)=="Male"?"男":str(2)=="Female"?"女":"未知";
            if(f.sex!="全部" && f.sex!=sex)continue;
            auto birth=QDate::fromString(str(3),Qt::ISODate),date=QDate::fromString(str(1),Qt::ISODate);
            int age=date.year()-birth.year();
            if(birth.addYears(age)>date)--age;
            if(birth.isValid()?(age<f.low || age>f.high):(f.low>0 || f.high<120))continue;
            auto answers=QJsonDocument::fromJson(q.value(6).toByteArray()).object();
            QString metric;
            auto def=ScaleCatalog::resolve(str(4),str(5));
            for(auto field:def["fields"].toArray()){
                auto item=field.toObject();
                if(item["type"]=="number" && item["label"].toString().contains("总分")){
                    metric=item["id"].toString();break;
                }
            }
            auto v=answers.value(metric);
            if(auto calculated=ScoreEngine::evaluate(str(4),str(5),answers)){metric="八项合计";v=*calculated;}
            QString state=metric.isEmpty()?"无总分字段":v.isDouble()?"有效":v.isObject()?v.toObject()["answer_state"].toString():v=="NA"?"不适用":"未采集";
            out.append(QStringList{site,str(0),str(1).left(7),sex,birth.isValid()?QString::number(age/5*5)+"–"+QString::number(age/5*5+4):"未知",
                str(4),str(5),v.isDouble()?QString::number(v.toDouble()):"",state,metric});
        }
    }
    return out;
}
void exportStudy(const Filters &f,QList<int> columns,QString path){
    auto rows=queryStudy(f);
    if(columns.isEmpty())throw QString("请选择导出字段");
    for(auto col:columns)check(col>=0 && col<fields.size());
    auto file=QFileInfo(path).fileName();
    audit(file,"科研导出申请",{},f.sites.join(",")+" / "+f.codes.join(","));
    QSaveFile output(path);
    if(!output.open(QIODevice::WriteOnly))throw output.errorString();
    QTextStream stream(&output);stream.setGenerateByteOrderMark(true);
    rows.prepend(fields);
    for(auto &r:rows){
        QStringList line;
        for(auto col:columns){
            auto s=r[col];
            if(s.trimmed().contains(QRegularExpression("^[=+@-]")))s.prepend("'");
            line<<QString("\"%1\"").arg(s.replace("\"","\"\""));
        }
        stream<<line.join(",")<<"\n";
    }
    stream.flush();
    if(stream.status()!=QTextStream::Ok || !output.commit())throw QString("导出失败");
    audit(file,"科研导出完成",{},QString::number(rows.size()-1));
}
Matrix quality(){
    check(admin());
    Matrix issues;
    auto q=run("SELECT a.assessmentId,a.scaleCode,a.scaleVersion,a.answers,a.hospitalId,a.status FROM assessments a "
        "UNION ALL SELECT i.task||'/'||i.scale,i.scale,i.version,i.answers,v.site,CASE WHEN i.complete THEN 'Submitted' ELSE 'Draft' END "
        "FROM task_items i JOIN tasks t ON t.id=i.task JOIN visits v ON v.id=t.visit WHERE i.rev>0 AND t.state<>'legacy' "
        "AND coalesce((SELECT event FROM review_events WHERE task=t.id ORDER BY seq DESC LIMIT 1),'')<>'archived'");
    while(q.next()){
        auto doc=QJsonDocument::fromJson(q.value(3).toByteArray());
        auto v=validateAssessmentAnswers(q.value(1).toString(),q.value(2).toString(),doc.object(),q.value(5)=="Submitted"?SaveMode::Submit:SaveMode::Draft);
        if(!doc.isObject() || !v.ok())issues<<QStringList{"错误",q.value(4).toString(),q.value(0).toString(),q.value(1).toString(),v.fieldErrors.value(0).field,v.message+" "+v.fieldErrors.value(0).message};
    }
    q=run("SELECT a.hospitalId,a.assessmentId,a.scaleCode FROM assessments a JOIN patients p ON p.patientId=a.patientId WHERE p.hospitalId<>a.hospitalId "
          "UNION ALL SELECT v.site,t.id,i.scale FROM tasks t JOIN visits v ON v.id=t.visit JOIN patients p ON p.patientId=v.patient "
          "JOIN task_items i ON i.task=t.id LEFT JOIN assessments a ON i.assessment=a.assessmentId WHERE p.hospitalId<>v.site "
          "OR a.patientId<>v.patient OR a.hospitalId<>v.site OR a.scaleCode<>i.scale OR a.scaleVersion<>i.version");
    while(q.next())issues<<QStringList{"错误",q.value(0).toString(),q.value(1).toString(),q.value(2).toString(),"关联","机构、患者、量表或版本不匹配"};
    q=run("PRAGMA foreign_key_check");
    while(q.next())issues<<QStringList{"错误","",q.value(1).toString(),q.value(0).toString(),q.value(2).toString(),"外键异常"};
    q=run("SELECT hospitalId,group_concat(assessmentId),scaleCode,assessmentDate FROM assessments WHERE status='Submitted' GROUP BY hospitalId,patientId,scaleCode,assessmentDate HAVING count(*)>1");
    while(q.next())issues<<QStringList{"复核",q.value(0).toString(),q.value(1).toString(),q.value(2).toString(),q.value(3).toString(),"同日同表复测"};
    auto name=QUuid::createUuid().toString();
    auto path=QSqlDatabase::database("adscale").databaseName();
    auto inspect=[&]{
        auto db=QSqlDatabase::addDatabase("QSQLITE",name);
        db.setConnectOptions("QSQLITE_OPEN_READONLY");db.setDatabaseName(path);
        if(!db.open())throw db.lastError().text();
        QFile file(":/storage/unified/spec/verify-sqlite.sql");
        if(!file.open(QIODevice::ReadOnly))throw QString("缺少官方验收脚本");
        QString statement;int count=0;
        while(!file.atEnd()){
            auto line=QString::fromUtf8(file.readLine());statement+=line;
            if(!line.trimmed().endsWith(';'))continue;
            QSqlQuery verify(db);
            if(!verify.exec(statement))throw verify.lastError().text();
            statement.clear();
            if(!verify.isSelect())continue;
            ++count;
            while(verify.next())issues<<QStringList{"错误",verify.value(1).toString(),verify.value(2).toString(),"公共答卷",
                verify.record().count()>3?verify.value(3).toString():"",verify.value(0).toString()};
        }
        if(count!=9)throw QString("官方核验未完整执行");
    };
    try{inspect();}catch(...){QSqlDatabase::removeDatabase(name);throw;}
    QSqlDatabase::removeDatabase(name);
    return issues;
}
QTableWidget *grid(QStringList headers){
    auto g=new QTableWidget(0,headers.size());g->setHorizontalHeaderLabels(headers);
    g->verticalHeader()->hide();g->verticalHeader()->setDefaultSectionSize(37);
    g->setShowGrid(false);g->setSelectionBehavior(QAbstractItemView::SelectRows);
    g->setSelectionMode(QAbstractItemView::SingleSelection);g->setEditTriggers(QAbstractItemView::NoEditTriggers);
    g->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);
    g->horizontalHeader()->setDefaultSectionSize(125);g->horizontalHeader()->setStretchLastSection(true);
    return g;
}
void fill(QTableWidget *g,const Matrix &rows){
    g->setUpdatesEnabled(false);g->setRowCount(rows.size());int row=0;
    for(auto &values:rows){
        int col=0;
        for(auto &s:values){auto cell=new QTableWidgetItem(s);cell->setToolTip(s);g->setItem(row,col++,cell);}
        ++row;
    }
    g->setUpdatesEnabled(true);
    if(g->rowCount())g->selectRow(0);
}
QPushButton *action(QBoxLayout *layout,QString label,std::function<void()> fn,bool primary=false){
    auto b=new QPushButton(label);if(primary)b->setObjectName("primary");layout->addWidget(b);
    QObject::connect(b,&QPushButton::clicked,b,[=]{guard(b,fn);});return b;
}
void research(QWidget *w,QVBoxLayout *body){
    auto split=new QHBoxLayout;body->addLayout(split,1);
    auto side=new QVBoxLayout;split->addLayout(side);
    auto make=[&](QString title){
        auto list=new QListWidget;list->setSelectionMode(QAbstractItemView::MultiSelection);list->setFixedWidth(190);
        list->setStyleSheet("QListWidget::item:selected{background:#d6eeef;color:#114c59;border-left:3px solid #127778}");
        auto bar=new QHBoxLayout;bar->addWidget(new QLabel(title));bar->addStretch();
        action(bar,"全选",[=]{list->selectAll();});action(bar,"清空",[=]{list->clearSelection();});
        side->addLayout(bar);side->addWidget(list,1);return list;
    };
    auto hospitals=make("机构");auto scales=make("量表");
    for(auto site:sites()){
        auto q=run("SELECT name FROM hospitals WHERE hospitalId=?",{site});q.next();
        auto item=new QListWidgetItem(q.value(0).toString(),hospitals);item->setData(Qt::UserRole,site);
    }
    for(auto code:ScaleCatalog::codes())scales->addItem(code);
    hospitals->selectAll();scales->selectAll();
    auto work=new QVBoxLayout;split->addLayout(work,1);
    auto bar=new QHBoxLayout;work->addLayout(bar);
    auto start=new QDateEdit(QDate::currentDate().addYears(-2));auto end=new QDateEdit(QDate::currentDate());
    for(auto d:{start,end}){d->setCalendarPopup(true);d->setDisplayFormat("yyyy-MM-dd");bar->addWidget(d);}
    auto sex=new QComboBox;sex->addItems({"全部","男","女","未知"});bar->addWidget(sex);
    auto low=new QSpinBox;auto high=new QSpinBox;
    bar->addWidget(new QLabel("年龄"));
    for(auto spin:{low,high}){spin->setRange(0,120);bar->addWidget(spin);}high->setValue(120);
    auto summary=new QLabel;summary->setObjectName("sub");work->addWidget(summary);
    auto output=grid(fields);output->setColumnWidth(1,144);
    for(int i:{0,2,3,4,5,6,7})output->setColumnWidth(i,70);
    output->setColumnWidth(2,98);output->setColumnWidth(5,105);
    output->setColumnWidth(8,110);work->addWidget(output,3);
    auto stats=grid({"量表 / 版本","记录","有效","缺失","无总分项","最小","均值","最大"});
    auto distribution=new QLabel;distribution->setWordWrap(true);distribution->setMaximumHeight(58);
    distribution->setTextFormat(Qt::PlainText);
    QObject::connect(stats,&QTableWidget::itemSelectionChanged,w,[=]{
        int row=stats->currentRow();
        if(row<0 || !stats->item(row,0)){distribution->clear();return;}
        auto key=stats->item(row,0)->text();
        QMap<double,int> freq;QMap<QString,int> states;
        for(int i=0;i<output->rowCount();++i){
            if(output->item(i,5)->text()+" / "+output->item(i,6)->text()!=key)continue;
            auto state=output->item(i,8)->text();
            if(state=="有效")++freq[output->item(i,7)->text().toDouble()];else ++states[state];
        }
        QStringList lines;
        for(auto score:freq.keys())lines<<QString("%1 分 × %2").arg(score).arg(freq[score]);
        for(auto state:states.keys())lines<<state+" × "+QString::number(states[state]);
        distribution->setText(key+"    "+lines.join("    "));
        distribution->setToolTip(distribution->text());
    });
    stats->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);work->addWidget(stats,2);work->addWidget(distribution);
    auto filters=[=]{
        Filters f;f.start=start->date();f.end=end->date();f.sex=sex->currentText();f.low=low->value();f.high=high->value();
        for(auto i:hospitals->selectedItems())f.sites<<i->data(Qt::UserRole).toString();
        for(auto i:scales->selectedItems())f.codes<<i->text();
        return f;
    };
    auto refresh=[=]{
        output->setRowCount(0);stats->setRowCount(0);summary->clear();distribution->clear();
        auto rows=queryStudy(filters());fill(output,rows);
        QMap<QString,QList<double>> groups;
        QMap<QString,int> counts,na;
        QSet<QString> patients;
        for(auto &r:rows){
            auto key=r[5]+" / "+r[6];++counts[key];patients.insert(r[1]);
            if(r[8]=="有效")groups[key]<<r[7].toDouble();
            if(r[8]=="无总分字段")++na[key];
        }
        Matrix totals;
        for(auto k:counts.keys()){
            auto v=groups[k];std::sort(v.begin(),v.end());
            double sum=0;for(auto n:v)sum+=n;
            totals<<QStringList{k,QString::number(counts[k]),QString::number(v.size()),QString::number(counts[k]-v.size()-na[k]),QString::number(na[k]),
                v.isEmpty()?"—":QString::number(v.first()),v.isEmpty()?"—":QString::number(sum/v.size(),'f',2),v.isEmpty()?"—":QString::number(v.last())};
        }
        fill(stats,totals);
        for(int i=0;i<stats->rowCount();++i)if(stats->item(i,0)->text().startsWith("ESS /")){stats->selectRow(i);break;}
        summary->setText(QString("去标识化结果    %1 人    %2 份有效记录    %3 组量表版本").arg(patients.size()).arg(rows.size()).arg(counts.size()));
    };
    action(bar,"查询",refresh,true);
    action(bar,"导出字段…",[=]{
        refresh();
        QDialog dialog(w);dialog.setWindowTitle("选择研究导出字段");auto layout=new QVBoxLayout(&dialog);
        QList<QCheckBox*> boxes;for(auto field:fields){auto b=new QCheckBox(field);b->setChecked(true);boxes<<b;layout->addWidget(b);}
        action(layout,"导出 CSV",[&]{
            QList<int> cols;for(int i=0;i<boxes.size();++i)if(boxes[i]->isChecked())cols<<i;
            auto file=QFileDialog::getSaveFileName(&dialog,"科研数据","study.csv","CSV (*.csv)");
            if(file.isEmpty())return;
            exportStudy(filters(),cols,file);dialog.accept();
        },true);
        dialog.exec();
    });
    refresh();
}
void manage(QWidget *w,QVBoxLayout *body,int index){
    check(admin());
    auto controls=new QHBoxLayout;body->addLayout(controls);
    auto filter=new QLineEdit;filter->setPlaceholderText("按当前表格内容搜索");filter->setMaximumWidth(240);
    controls->addWidget(filter);
    auto info=new QLabel;controls->addWidget(info);controls->addStretch();
    QMap<int,QStringList> headers{
        {12,{"级别","机构","记录 / 答卷","量表","字段","问题","复核"}},
        {13,{"编号","机构名称","科室","患者数","人员数"}},
        {14,{"账号","姓名","角色","所属机构","科室","状态","跨院授权及到期日"}},
        {15,{"时间","账号","操作","对象","变更前","变更后","原因"}},
        {16,{"量表","版本","状态","定义 SHA-256","历史评估数"}}};
    auto view=grid(headers[index]);body->addWidget(view,1);
    auto detail=new QPlainTextEdit;detail->setReadOnly(true);detail->setMaximumHeight(130);body->addWidget(detail);
    auto reload=[=]{
        check(admin());filter->clear();Matrix rows;
        if(index==12){
            rows=quality();
            for(auto &r:rows){
                auto note=run("SELECT actor,note FROM qc_notes WHERE issue=?",{r.join("|")});
                r<< (note.next()?note.value(0).toString()+" · "+note.value(1).toString():"待复核");
            }
            info->setText(QString("官方 9 类检查已执行    本地及公共问题 %1 项").arg(rows.size()));
            if(rows.isEmpty())detail->setPlainText("必填、类型、版本、分值、同日重复、外键及统一字典校验已完成。");
        }else{
            static const QMap<int,QString> sql{
                {13,"SELECT hospitalId,name,(SELECT group_concat(name,' / ') FROM departments WHERE site=hospitalId),(SELECT count(*) FROM patients p WHERE p.hospitalId=h.hospitalId),(SELECT count(*) FROM accounts WHERE site=h.hospitalId) FROM hospitals h ORDER BY hospitalId"},
                {14,"SELECT a.login,display,role,h.name,d.name,CASE enabled WHEN 1 THEN '启用' ELSE '停用' END,(SELECT group_concat(site||' 至 '||untilDay) FROM site_grants WHERE login=a.login) FROM accounts a JOIN hospitals h ON a.site=h.hospitalId LEFT JOIN departments d ON d.id=a.department ORDER BY a.site,role"},
                {15,"SELECT strftime('%Y-%m-%d %H:%M:%S',at,'localtime'),actor,action,target,beforeValue,afterValue,reason FROM audit_events ORDER BY id DESC"},
                {16,"SELECT code,version,CASE enabled WHEN 1 THEN '启用' ELSE '停用' END,digest,(SELECT count(*) FROM assessments WHERE scaleCode=code AND scaleVersion=version) FROM catalog_versions ORDER BY code"}};
            auto q=run(sql[index]);
            while(q.next()){
                QStringList line;for(int i=0;i<q.record().count();++i)line<<q.value(i).toString();rows<<line;
            }
            info->setText(rows.isEmpty()?QStringLiteral("暂无记录"):QString("共 %1 条").arg(rows.size()));
        }
        fill(view,rows);
    };
    auto selection=[=]{
        int r=view->currentRow();if(r<0 || view->isRowHidden(r))throw QString("请先选择记录");
        QStringList values;for(int i=0;i<view->columnCount();++i)values<<view->item(r,i)->text();
        return values;
    };
    QObject::connect(view,&QTableWidget::itemSelectionChanged,w,[=]{
        int r=view->currentRow();if(r<0)return;
        QStringList lines;for(int i=0;i<view->columnCount();++i)if(view->item(r,i))lines<<view->horizontalHeaderItem(i)->text()+"   "+view->item(r,i)->text();
        detail->setPlainText(lines.join("\n"));
    });
    QObject::connect(filter,&QLineEdit::textChanged,w,[=](QString key){
        for(int r=0;r<view->rowCount();++r){
            bool found=false;
            for(int i=0;i<view->columnCount();++i)if(view->item(r,i)->text().contains(key,Qt::CaseInsensitive))found=true;
            view->setRowHidden(r,!found);
        }
    });
    auto change=[=](std::function<void()> fn){mutate([&]{check(admin());fn();});reload();};
    if(index==13){
        action(controls,"新增机构",[=]{
            auto code=QInputDialog::getText(w,"新增机构","机构编码");if(code.trimmed().isEmpty())return;
            auto name=QInputDialog::getText(w,"新增机构","机构名称");if(name.trimmed().isEmpty())return;
            change([&]{run("INSERT INTO hospitals VALUES(?,?)",{code,name});audit(code,"新增机构",{},name);});
        },true);
        for(bool dept:{false,true})action(controls,dept?"新增科室":"修改名称",[=]{
            auto row=selection();auto name=QInputDialog::getText(w,row[1],dept?"科室名称":"新的机构名称");if(name.trimmed().isEmpty())return;
            change([&]{
                if(dept)run("INSERT INTO departments VALUES(?,?,?)",{QUuid::createUuid().toString(),row[0],name});
                else run("UPDATE hospitals SET name=? WHERE hospitalId=?",{name,row[0]});
                audit(row[0],dept?"新增科室":"更新机构",row[1],name);
            });
        });
    }
    if(index==14){
        auto form=[=](bool add,bool grant){
            QStringList row;if(!add)row=selection();
            QDialog dialog(w);dialog.setMinimumWidth(420);dialog.setWindowTitle(add?"创建用户":row.first());
            auto layout=new QFormLayout(&dialog);
            auto site=new QComboBox;auto dep=new QComboBox(&dialog);
            auto q=run("SELECT hospitalId,name FROM hospitals ORDER BY hospitalId");
            while(q.next())site->addItem(q.value(1).toString(),q.value(0));
            layout->addRow("机构",site);
            if(grant){
                dep->hide();
                auto date=new QDateEdit(QDate::currentDate().addMonths(3));date->setMinimumDate(QDate::currentDate());date->setCalendarPopup(true);
                layout->addRow("授权至",date);auto buttons=new QHBoxLayout;layout->addRow(buttons);
                for(bool revoke:{false,true})action(buttons,revoke?"撤销授权":"授予访问",[&,revoke]{
                    auto target=site->currentData().toString();
                    change([&]{
                        if(revoke)run("DELETE FROM site_grants WHERE login=? AND site=?",{row[0],target});
                        else run("INSERT OR REPLACE INTO site_grants VALUES(?,?,?)",{row[0],target,date->date().toString(Qt::ISODate)});
                        audit(row[0],revoke?"撤销授权":"跨院授权",row[6],target+" "+date->date().toString(Qt::ISODate));
                    });dialog.accept();
                });
                dialog.exec();return;
            }
            auto update=[=]{
                dep->clear();dep->addItem("未分配");
                auto depts=run("SELECT id,name FROM departments WHERE site=?",{site->currentData()});
                while(depts.next())dep->addItem(depts.value(1).toString(),depts.value(0));
            };
            QObject::connect(site,&QComboBox::currentIndexChanged,&dialog,update);update();
            auto id=new QLineEdit;auto name=new QLineEdit;auto pass=new QLineEdit;auto r=new QComboBox;
            pass->setEchoMode(QLineEdit::Password);r->addItems(roles);
            if(!add){
                check(row[0]!=login);id->setText(row[0]);id->setEnabled(false);name->setText(row[1]);r->setCurrentText(row[2]);
                site->setCurrentText(row[3]);dep->setCurrentText(row[4]);pass->setPlaceholderText("留空保留密码");
            }
            layout->addRow("科室",dep);layout->addRow("登录账号",id);layout->addRow("姓名",name);
            layout->addRow("角色",r);layout->addRow("密码",pass);
            auto save=new QPushButton("保存");layout->addRow(save);
            QObject::connect(save,&QPushButton::clicked,&dialog,[&]{guard(&dialog,[&]{
                change([&]{
                    if(add)account(id->text(),name->text(),pass->text(),r->currentText(),site->currentData().toString(),dep->currentData().toString());
                    else{
                        if(name->text().trimmed().isEmpty())throw QString("请填写姓名");
                        run("UPDATE accounts SET display=?,role=?,site=?,department=? WHERE login=?",{name->text(),r->currentText(),site->currentData(),dep->currentData(),row[0]});
                        if(!pass->text().isEmpty()){
                            if(pass->text().size()<10)throw QString("至少 10 位密码");
                            auto salt=QUuid::createUuid().toRfc4122();
                            run("UPDATE accounts SET salt=?,verifier=? WHERE login=?",{salt,derive(pass->text(),salt),row[0]});
                            audit(row[0],"重置密码");
                        }
                        audit(row[0],"修改用户",row.join(" / "),name->text()+" / "+r->currentText()+" / "+site->currentText()+" / "+dep->currentText());
                    }
                });dialog.accept();
            });});
            dialog.exec();
        };
        action(controls,"新增用户",[=]{form(true,false);},true);
        action(controls,"编辑角色",[=]{form(false,false);});
        action(controls,"跨院授权",[=]{form(false,true);});
    }
    if(index==14 || index==16)action(controls,"启用 / 停用",[=]{
        auto row=selection();check(index!=14 || row[0]!=login);
        auto reason=QInputDialog::getText(w,"状态变更","变更原因");if(reason.trimmed().isEmpty())return;
        change([&]{
            auto state=row[index==14?5:2];int enabled=state=="启用"?0:1;
            if(index==14)run("UPDATE accounts SET enabled=? WHERE login=?",{enabled,row[0]});
            else run("UPDATE catalog_versions SET enabled=? WHERE code=? AND version=?",{enabled,row[0],row[1]});
            audit(row[0],index==14?"用户状态":"版本状态",state,enabled?"启用":"停用",reason);
        });
    });
    if(index==12)action(controls,"记录复核意见",[=]{
        auto row=selection();row.removeLast();
        auto note=QInputDialog::getText(w,"质量复核","意见");if(note.trimmed().isEmpty())return;
        change([&]{run("INSERT OR REPLACE INTO qc_notes VALUES(?,?,?,?)",{row.join("|"),login,QDateTime::currentDateTimeUtc().toString(Qt::ISODate),note});audit(row[2],"质控复核",{},note);});
    });
    action(controls,"刷新",reload);
    if(index==15)view->setColumnWidth(0,196);
    if(index==16)view->setColumnWidth(3,430);
    if(index==13)view->setColumnWidth(2,300);
    if(index==14)view->setColumnWidth(3,170);
    reload();
}
}
QWidget *page(int index){
    auto w=new QWidget;auto body=new QVBoxLayout(w);body->setContentsMargins(20,20,20,16);body->setSpacing(14);
    auto title=new QLabel(QStringList{"科研数据中心","数据质量","医院与科室","用户与权限","操作审计","版本管理"}.at(index-11));
    title->setObjectName("heading");body->addWidget(title);
    guard(w,[&]{if(index==11)research(w,body);else manage(w,body,index);});
    return w;
}


#ifdef AD_ACCESS_TEST
void testAccess(IRecordService &records){
    auto expect=[](bool ok,QString what){if(!ok)throw "失败 "+what;};
    auto denied=[&](auto fn,QString what){try{fn();}catch(const QString &){return;}throw "越权 "+what;};
    auto scalar=[](QString sql){auto q=run(sql);if(!q.next())throw sql;return q.value(0).toString();};
    registerVersions();seed(records);
    auto enter=[&](QString user){expect(signIn(user,"CourseDemo!26"),user);};
    expect(!signIn("admin1","wrong"),"密码");
    enter("admin1");
    const auto saved=Snapshots::save();
    run("UPDATE accounts SET enabled=0 WHERE login='entry1'");
    Snapshots::restore(saved);
    expect(scalar("SELECT enabled FROM accounts WHERE login='entry1'")=="1","恢复账号");
    expect(scalar("SELECT count(*) FROM tasks")=="600" && scalar("SELECT count(*) FROM task_items")=="2000" &&
           scalar("SELECT count(DISTINCT scaleCode) FROM assessments")=="21","样本规模");
    auto issues=quality();
    if(!issues.isEmpty())throw issues.first().join("/");
    auto db=QSqlDatabase::database("adscale");
    expect(db.transaction(),"质控测试事务");
    run("UPDATE assessments SET answers='{}' WHERE rowid=(SELECT min(rowid) FROM assessments WHERE scaleCode='ESS')");
    expect(!quality().isEmpty(),"空答卷检出");db.rollback();
    auto one=scalar("SELECT patientId FROM patients WHERE hospitalId='SIM-1' LIMIT 1");
    auto two=scalar("SELECT patientId FROM patients WHERE hospitalId='SIM-2' LIMIT 1");
    Filters f{{"SIM-1","SIM-2"},{"ESS","FAQ"},QDate::currentDate().addYears(-2),QDate::currentDate(),"全部"};
    enter("entry1");
    denied([]{Snapshots::save();},"非管理员备份");
    expect(records.getPatient(one).ok() && !records.getPatient(two).ok(),"机构隔离");
    denied([&]{queryStudy(f);},"科研");
    denied([&]{Workflow({"entry1","SIM-1",true,true}).list();},"冒用审核");
    run("UPDATE catalog_versions SET enabled=0 WHERE code='ESS'");
    Workflow wf({"entry1","SIM-1",true});
    AssessmentInput disabled={{},one,"SIM-1","ESS","1.0",QDate::currentDate(),validAnswers("ESS")};
    expect(records.saveAssessment(disabled,SaveMode::Draft).code==ErrorCode::Conflict,"旧入口停用");
    expect(db.transaction(),"拒绝后事务未释放");db.rollback();
    denied([&]{wf.create(one,"首次评估",QDate::currentDate(),{"ESS"});},"停用量表");
    run("UPDATE catalog_versions SET enabled=1 WHERE code='ESS'");
    wf.create(one,"首次评估",QDate::currentDate(),{"ESS"});
    expect(records.saveAssessment(disabled,SaveMode::Submit).code==ErrorCode::Conflict,"不能直接发布");
    auto filtered=f;filtered.sex="女";filtered.codes={"ESS"};filtered.sites={"SIM-1"};
    enter("review1");
    expect(!records.savePatient({{},"SIM-1","X","测试",Sex::Unknown,{}}).ok(),"审核员写入");
    Workflow doctor({"review1","SIM-1",true,true});
    bool reviewed=false;
    for(auto t:doctor.list())if(t.phase=="pending" || t.state=="pending"){
        if(t.phase=="approved" || t.phase=="archived")continue;
        doctor.decide(t,"approved","测试审核");reviewed=true;break;
    }
    expect(reviewed,"审核");
    enter("study1");
    expect(!records.getPatient(one).ok() && !records.findAssessments({}).ok(),"科研原始数据");
    auto women=queryStudy(filtered);
    expect(!women.isEmpty(),"组合查询");
    for(auto &row:women)expect(row[3]=="女" && row[5]=="ESS" && row[0]=="SIM-1","组合过滤");
    filtered.low=119;expect(queryStudy(filtered).isEmpty(),"年龄过滤");
    filtered.low=0;filtered.start=filtered.end;expect(queryStudy(filtered).isEmpty(),"日期过滤");
    auto rows=queryStudy(f);
    expect(rows.size()==460 && rows.first()[1].size()>=32,"跨院汇总 "+QString::number(rows.size()));
    QTemporaryDir tmp;auto path=tmp.filePath("study.csv");
    exportStudy(f,{0,1,5,7},path);
    QFile csv(path);expect(csv.open(QIODevice::ReadOnly),"CSV");
    auto data=csv.readAll();expect(!data.contains(one.toUtf8()) && !data.contains("虚构患者") && data.count('\n')==461,"导出脱敏");
    run("UPDATE site_grants SET untilDay='2000-01-01'");
    denied([&]{exportStudy(f,{0},path);},"过期授权");
    denied([&]{run("DELETE FROM audit_events");},"删除审计");
    denied([&]{run("UPDATE audit_events SET actor='x'");},"修改审计");
    run("UPDATE accounts SET enabled=0 WHERE login='study1'");
    expect(sites().isEmpty() && !signIn("study1","CourseDemo!26"),"停用账号");
    qInfo()<<"PASS full demo, role isolation, grants, versions, quality, CSV and audit";
}
#endif

}
