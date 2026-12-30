#include "pages/notice.h"
#include "research.h"
#include "workstationtheme.h"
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
                if(v==2 && i<6)day=QDate::currentDate().addDays(-i);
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
                if(v==1 && i<10 && i!=5){
                    const int days=i==0?-2:14+i;
                    entry.plan(id,QDate::currentDate().addDays(days),"entry"+QString::number(s+1),"定期复测");
                }
                if(v==2 && i==5)
                    entry.plan(id,QDate::currentDate().addDays(3),"entry"+QString::number(s+1),"定期复测");
            }
        }
    }
    run("INSERT INTO site_grants VALUES('study1','SIM-2',?)",{QDate::currentDate().addYears(1).toString(Qt::ISODate)});
}
namespace {
void guard(QWidget *w,std::function<void()> fn){
    try{fn();}catch(const QString &err){Notice::warning(w,"操作未完成",err);}
}
}
bool confirmOperator(const QString &password){
    auto q=run("SELECT salt,verifier FROM accounts WHERE login=? AND enabled=1",{login});
    return q.next() && derive(password,q.value(0).toByteArray())==q.value(1).toByteArray();
}
bool isDemoSession(){return demoSession;}
void signOut(){
    if(!enforced || login.isEmpty())return;
    mutate([]{
        audit(login,"退出登录");
        run("UPDATE current_actor SET actor='anonymous' WHERE id=1");
    });
    login.clear();
}
bool authenticate(bool clinic,bool trial){
    demoSession=clinic;
    registerVersions();
    bool initial=!run("SELECT 1 FROM accounts").next();
    QDialog d;
    d.setWindowTitle("AD 临床认知评估平台");
    d.setObjectName("loginDialog");
    d.setMinimumWidth(448);
    d.setStyleSheet(R"(
        QDialog#loginDialog {background:white}
        QLabel,QPushButton,QLineEdit,QComboBox {font:14px "Microsoft YaHei";color:#213b4e}
        QLabel#loginHeading {font-size:23px;font-weight:600;color:#24272d}
        QLabel#mode {font-size:13px;font-weight:600;background:#e3f4ef;color:#10655f;padding:4px 9px;border-radius:4px}
        QLabel#hint {font-size:13px;color:#526577}
        QFrame#examples {background:#f4f7fa;border:1px solid #e0e7ed;border-radius:8px}
        QLineEdit,QComboBox,QPushButton {background:white;border:1px solid #ccd7df;min-height:22px;padding:7px 10px;border-radius:5px}
        QComboBox {font-size:13px;padding:4px 9px}
        QLineEdit:focus,QComboBox:focus,QPushButton:focus {border:1px solid #0f766e}
        QPushButton:hover {background:#edf6f6}
        QPushButton:checked {background:#def3ef;color:#075e57;border-color:#229487;font-weight:600}
        QPushButton#signIn {background:#0f766e;border:1px solid #0f766e;color:white;font-size:15px;font-weight:600;padding:9px}
        QPushButton#signIn:hover {background:#0b635c}
    )");
    auto layout=new QVBoxLayout(&d);
    layout->setSpacing(12);layout->setContentsMargins(28,24,28,24);
    auto top=new QHBoxLayout;
    auto heading=new QLabel(initial?"建立首个管理员":"临床工作台登录");heading->setObjectName("loginHeading");
    top->addWidget(heading);top->addStretch();layout->addLayout(top);
    auto id=new QLineEdit;auto secret=new QLineEdit;
    id->setObjectName("accountId");secret->setObjectName("password");
    id->setPlaceholderText("请输入账号");secret->setEchoMode(QLineEdit::Password);
    secret->setPlaceholderText(initial?"至少 10 位":"请输入密码");
    if(clinic && !initial){
        auto mode=new QLabel(trial?"临时体验":"虚构演示");mode->setObjectName("mode");top->addWidget(mode);
        auto panel=new QFrame;panel->setObjectName("examples");layout->addSpacing(2);layout->addWidget(panel);
        auto options=new QVBoxLayout(panel);options->setContentsMargins(14,12,14,14);options->setSpacing(10);
        auto row=new QHBoxLayout;options->addLayout(row);
        row->addWidget(new QLabel("选择示例账号"));row->addStretch();
        auto site=new QComboBox;site->setObjectName("demoSite");site->setAccessibleName("示例机构");
        for(int n=1;n<=5;++n){
            auto q=run("SELECT name FROM hospitals WHERE hospitalId=?",{"SIM-"+QString::number(n)});
            site->addItem(QString("%1   %2").arg(n).arg(q.next()?q.value(0).toString():"演示机构"),n);
        }
        site->setMaximumWidth(215);row->addWidget(site);
        auto presets=new QButtonGroup(panel);presets->setExclusive(true);
        auto choices=new QHBoxLayout;choices->setSpacing(6);options->addLayout(choices);
        const QStringList prefixes{"entry","review","study","admin"};
        for(int k=0;k<roles.size();++k){
            auto b=new QPushButton(roles[k]);b->setCheckable(true);b->setAutoDefault(false);
            b->setObjectName("preset_"+prefixes[k]);b->setCursor(Qt::PointingHandCursor);
            presets->addButton(b,k);choices->addWidget(b,1);
        }
        auto fill=[=]{
            if(presets->checkedId()<0)return;
            id->setText(prefixes.at(presets->checkedId())+site->currentData().toString());
            secret->setText("CourseDemo!26");
        };
        QObject::connect(presets,&QButtonGroup::idClicked,&d,fill);
        QObject::connect(site,&QComboBox::currentIndexChanged,&d,fill);
        QObject::connect(id,&QLineEdit::textEdited,&d,[=]{
            presets->setExclusive(false);
            if(auto b=presets->checkedButton())b->setChecked(false);
            presets->setExclusive(true);
        });
        presets->button(trial?0:3)->setChecked(true);fill();
    }
    auto fields=new QFormLayout;fields->setHorizontalSpacing(16);fields->setVerticalSpacing(12);
    fields->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    fields->addRow("账号",id);fields->addRow("密码",secret);layout->addLayout(fields);
    auto enter=new QPushButton(initial?"创建管理员并登录":"登录");
    enter->setObjectName("signIn");enter->setDefault(true);enter->setCursor(Qt::PointingHandCursor);
    layout->addSpacing(2);layout->addWidget(enter);
    if(clinic){
        auto hint=new QLabel(trial?"切换账号保留数据。关闭程序后仅保留已导出的文件。":
                                "演示数据会保存在本机。请仅使用虚构资料。");
        hint->setObjectName("hint");hint->setWordWrap(true);hint->setMinimumWidth(350);
        layout->addWidget(hint);
    }
    id->setFocus();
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
struct QualityResult {
    Matrix issues;
    int answers=0;
    QList<int> counts;
    QString error;
};
QualityResult inspectQuality(QSqlDatabase db){
    QualityResult result;
    auto &issues=result.issues;
    auto query=[&](const QString &sql){return Access::run(sql,{},db);};
    int previous=0;
    auto stage=[&]{
        result.counts.append(int(issues.size())-previous);
        previous=int(issues.size());
    };
    auto q=query("SELECT a.assessmentId,a.scaleCode,a.scaleVersion,a.answers,a.hospitalId,a.status FROM assessments a "
        "UNION ALL SELECT i.task||'/'||i.scale,i.scale,i.version,i.answers,v.site,CASE WHEN i.complete THEN 'Submitted' ELSE 'Draft' END "
        "FROM task_items i JOIN tasks t ON t.id=i.task JOIN visits v ON v.id=t.visit WHERE i.rev>0 AND t.state<>'legacy' "
        "AND coalesce((SELECT event FROM review_events WHERE task=t.id ORDER BY seq DESC LIMIT 1),'')<>'archived'");
    while(q.next()){
        if(QThread::currentThread()->isInterruptionRequested())throw QString("检查已取消");
        ++result.answers;
        auto doc=QJsonDocument::fromJson(q.value(3).toByteArray());
        auto v=validateAssessmentAnswers(q.value(1).toString(),q.value(2).toString(),doc.object(),q.value(5)=="Submitted"?SaveMode::Submit:SaveMode::Draft);
        if(!doc.isObject() || !v.ok())issues<<QStringList{"错误",q.value(4).toString(),q.value(0).toString(),q.value(1).toString(),v.fieldErrors.value(0).field,v.message+" "+v.fieldErrors.value(0).message};
    }
    if(q.lastError().isValid())throw q.lastError().text();
    stage();q=query("SELECT a.hospitalId,a.assessmentId,a.scaleCode FROM assessments a JOIN patients p ON p.patientId=a.patientId WHERE p.hospitalId<>a.hospitalId "
          "UNION ALL SELECT v.site,t.id,i.scale FROM tasks t JOIN visits v ON v.id=t.visit JOIN patients p ON p.patientId=v.patient "
          "JOIN task_items i ON i.task=t.id LEFT JOIN assessments a ON i.assessment=a.assessmentId WHERE p.hospitalId<>v.site "
          "OR a.patientId<>v.patient OR a.hospitalId<>v.site OR a.scaleCode<>i.scale OR a.scaleVersion<>i.version");
    while(q.next())issues<<QStringList{"错误",q.value(0).toString(),q.value(1).toString(),q.value(2).toString(),"关联","机构、患者、量表或版本不匹配"};
    if(q.lastError().isValid())throw q.lastError().text();
    stage();q=query("PRAGMA foreign_key_check");
    while(q.next())issues<<QStringList{"错误","",q.value(1).toString(),q.value(0).toString(),q.value(2).toString(),"外键异常"};
    if(q.lastError().isValid())throw q.lastError().text();
    stage();q=query("SELECT hospitalId,group_concat(assessmentId),scaleCode,assessmentDate FROM assessments WHERE status='Submitted' GROUP BY hospitalId,patientId,scaleCode,assessmentDate HAVING count(*)>1");
    while(q.next())issues<<QStringList{"复核",q.value(0).toString(),q.value(1).toString(),q.value(2).toString(),q.value(3).toString(),"同日同表复测"};
    if(q.lastError().isValid())throw q.lastError().text();
    stage();
    {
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
            if(verify.lastError().isValid())throw verify.lastError().text();
        }
        if(count!=9)throw QString("官方核验未完整执行");
    }
    stage();
    return result;
}

// The worker owns its SQLite handle and reads one consistent snapshot.
class QualityScan final : public QThread {
    QString path;
public:
    QualityResult result;
    explicit QualityScan(QWidget *owner):QThread(owner),path(QSqlDatabase::database("adscale").databaseName()){}
    ~QualityScan() override {requestInterruption();wait();}
    void run() override {
        const auto key=QUuid::createUuid().toString();
        auto cleanup=qScopeGuard([&]{QSqlDatabase::removeDatabase(key);});
        try{
            auto db=QSqlDatabase::addDatabase("QSQLITE",key);
            db.setDatabaseName(path);
            db.setConnectOptions("QSQLITE_OPEN_READONLY;QSQLITE_BUSY_TIMEOUT=3000");
            if(!db.open() || !db.transaction())throw db.lastError().text();
            result=inspectQuality(db);
            auto notes=Access::run("SELECT issue,actor,note FROM qc_notes",{},db);
            QHash<QString,QString> saved;
            while(notes.next())saved.insert(notes.value(0).toString(),notes.value(1).toString()+" · "+notes.value(2).toString());
            if(notes.lastError().isValid())throw notes.lastError().text();
            for(auto &row:result.issues)row<<saved.value(row.join("|"),"待复核");
        }catch(const QString &err){result.error=err.isEmpty()?QString("无法读取数据库"):err;}
        catch(...){result.error="质控执行失败，请重新检查";}
    }
};

QTableWidget *grid(QStringList headers){
    auto g=new QTableWidget(0,headers.size());g->setHorizontalHeaderLabels(headers);
    g->horizontalHeader()->setDefaultAlignment(Qt::AlignVCenter|Qt::AlignLeft);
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

// Aggregate only rows returned by the same permission-checked study query as exploration.
class DistributionChart final:public QWidget {
    bool vertical;
    QList<QPair<QString,int>> bars;
public:
    explicit DistributionChart(bool columns):vertical(columns){setMinimumHeight(168);}
    void display(const QMap<QString,int> &values){
        bars.clear();QStringList labels;
        for(auto it=values.cbegin();it!=values.cend();++it){
            bars.append({it.key(),it.value()});labels<<it.key()+"  "+QString::number(it.value());
        }
        if(!vertical)std::stable_sort(bars.begin(),bars.end(),[](const auto &a,const auto &b){return a.second>b.second;});
        setAccessibleName(labels.join("，"));setToolTip(labels.join("\n"));update();
    }
    void paintEvent(QPaintEvent*)override{
        QPainter p(this);p.setRenderHint(QPainter::Antialiasing);
        if(bars.isEmpty()){p.drawText(rect(),Qt::AlignCenter,"暂无数据");return;}
        int peak=1;
        for(const auto &b:bars)peak=qMax(peak,b.second);
        const int n=vertical?bars.size():qMin(6,int(bars.size()));
        const int step=vertical?width()/n:height()/n;
        for(int i=0;i<n;++i){
            auto [name,count]=bars[i];p.setPen(QColor("#404751"));
            if(vertical){
                const int x=i*step,base=height()-29,h=(base-26)*count/peak;
                p.drawText(x,base,step,28,Qt::AlignCenter,name);
                p.drawText(x,base-h-25,step,24,Qt::AlignCenter,QString::number(count));
                p.fillRect(x+step/5,base-h,step*3/5,h,QColor(count==peak?"#007f76":"#58b6ab"));
            }else{
                const int y=i*step,len=qMax(0,width()-152)*count/peak;
                p.drawText(0,y,93,step,Qt::AlignVCenter,p.fontMetrics().elidedText(name,Qt::ElideRight,90));
                p.fillRect(96,y+step/2-8,len,16,QColor("#007f76"));
                p.drawText(103+len,y,49,step,Qt::AlignVCenter,QString::number(count));
            }
        }
    }
};
void overview(QWidget *w,QVBoxLayout *body){
    auto head=new QHBoxLayout;body->addLayout(head);
    auto title=new QLabel("数据概览");title->setObjectName("heading");head->addWidget(title,1);
    auto site=new QComboBox(w);site->setObjectName("overviewScope");site->setAccessibleName("统计机构");
    auto period=new QComboBox;
    auto ids=sites();site->addItem(QString("已授权机构  %1").arg(ids.size()));
    QMap<QString,QString> names;
    for(auto id:ids){
        auto q=run("SELECT name FROM hospitals WHERE hospitalId=?",{id});
        if(q.next()){names[id]=q.value(0).toString();site->addItem(names[id],id);}
    }
    period->addItems({"近两年","近一年","近半年","全部时间"});if(ids.size()>1)head->addWidget(site);
    else site->hide();
    head->addWidget(period);
    auto totals=new QHBoxLayout;body->addSpacing(10);body->addLayout(totals);
    QList<QLabel*> values;
    for(auto name:{"覆盖机构","研究对象","有效记录"}){
        auto part=new QVBoxLayout;totals->addLayout(part,1);
        part->addWidget(new QLabel(name));auto value=new QLabel;values<<value;value->setObjectName("number");part->addWidget(value);
    }
    auto line=[body]{auto rule=new QFrame;rule->setObjectName("divider");rule->setFixedHeight(1);body->addWidget(rule);};
    line();
    auto charts=new QHBoxLayout;body->addLayout(charts,3);charts->setSpacing(45);
    auto chart=[charts](QString caption,bool vertical){
        auto group=new QVBoxLayout;charts->addLayout(group,1);
        auto title=new QLabel(caption);title->setObjectName("name");group->addWidget(title);
        auto plot=new DistributionChart(vertical);group->addWidget(plot,1);return plot;
    };
    auto scales=chart("量表分布 · 前六项",false);
    auto ages=chart("年龄分布 · 按最近一次评估",true);
    line();
    auto heading=new QLabel("机构明细");heading->setObjectName("name");body->addWidget(heading);
    auto table=grid({"机构","研究对象","量表种类","有效记录"});
    table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);body->addWidget(table,2);
    auto update=[=]{
        auto selected=site->currentIndex()?QStringList{site->currentData().toString()}:ids;
        const auto end=QDate::currentDate();
        auto start=period->currentIndex()==3?QDate(1,1,1):end.addMonths(-QList<int>{24,12,6}.at(period->currentIndex()));
        Matrix rows;
        if(!selected.isEmpty())rows=queryStudy({selected,ScaleCatalog::codes(),start,end,"全部"});
        QMap<QString,QSet<QString>> subjects,codes;QMap<QString,int> counts,byCode,byAge;
        QMap<QString,QPair<QString,QString>> latest;
        for(const auto &r:rows){
            subjects[r[0]].insert(r[1]);codes[r[0]].insert(r[5]);++counts[r[0]];++byCode[r[5]];
            if(!latest.contains(r[1]))latest.insert(r[1],{r[2],r[4]});
        }
        for(const auto &item:latest){
            int age=item.second.section("–",0,0).toInt();
            ++byAge[item.second=="未知"?"未知":age<50?"50岁以下":age>=80?"80岁以上":QString("%1–%2").arg(age/10*10).arg(age/10*10+9)];
        }
        values[0]->setText(QString::number(selected.size())+" 家");
        values[1]->setText(QString::number(latest.size())+" 人");
        values[2]->setText(QString::number(rows.size())+" 份");
        scales->display(byCode);ages->display(byAge);
        Matrix detail;
        for(auto id:selected)detail<<QStringList{names.value(id,id),QString::number(subjects[id].size()),QString::number(codes[id].size()),QString::number(counts[id])};
        fill(table,detail);table->clearSelection();
    };
    for(auto box:{site,period})QObject::connect(box,&QComboBox::currentIndexChanged,w,[=]{guard(w,update);});
    update();
}

// Let the label and whitespace toggle the same checkbox as the indicator.
class FilterList final : public QListWidget {
    QPersistentModelIndex pressedIndex;
protected:
    void mousePressEvent(QMouseEvent *e) override {
        pressedIndex=indexAt(e->pos());
        QListWidget::mousePressEvent(e);
    }
    void mouseReleaseEvent(QMouseEvent *e) override {
        auto index=indexAt(e->pos());
        if(e->button()==Qt::LeftButton && index.isValid() && index==pressedIndex){
            auto entry=item(index.row());
            auto before=entry->checkState();
            QListWidget::mouseReleaseEvent(e);
            if(entry->checkState()==before)entry->setCheckState(before==Qt::Checked?Qt::Unchecked:Qt::Checked);
        }else QListWidget::mouseReleaseEvent(e);
        pressedIndex=QModelIndex();
    }
};
void research(QWidget *w,QVBoxLayout *body,QHBoxLayout *head,Filters &studyScope){
    auto split=new QHBoxLayout;body->addLayout(split,1);
    auto side=new QVBoxLayout;split->addLayout(side);
    auto make=[&](QString title){
        auto list=new FilterList;list->setSelectionMode(QAbstractItemView::NoSelection);list->setCursor(Qt::PointingHandCursor);list->setFixedWidth(196);
        list->setAccessibleName(title);
        auto bar=new QHBoxLayout;bar->addWidget(new QLabel(title));bar->addStretch();
        auto select=new QPushButton("全选"),clear=new QPushButton("清空");
        bar->addWidget(select);bar->addWidget(clear);
        auto sync=[=]{
            int checked=0;
            for(int i=0;i<list->count();++i)checked+=list->item(i)->checkState()==Qt::Checked;
            select->setEnabled(checked<list->count());clear->setEnabled(checked>0);
        };
        QObject::connect(list,&QListWidget::itemChanged,w,sync);
        sync();
        for(bool all:{true,false})QObject::connect(all?select:clear,&QPushButton::clicked,w,[=]{
            for(int i=0;i<list->count();++i)list->item(i)->setCheckState(all?Qt::Checked:Qt::Unchecked);
        });
        side->addLayout(bar);side->addWidget(list,1);return list;
    };
    auto hospitals=make("机构");auto scales=make("量表");
    for(auto site:sites()){
        auto q=run("SELECT name FROM hospitals WHERE hospitalId=?",{site});q.next();
        auto item=new QListWidgetItem(q.value(0).toString(),hospitals);item->setData(Qt::UserRole,site);
    }
    for(auto code:ScaleCatalog::codes())scales->addItem(code);
    for(auto list:{hospitals,scales})for(int i=0;i<list->count();++i){
        auto item=list->item(i);
        bool on=!studyScope.start.isValid() || (list==hospitals?
            studyScope.sites.contains(item->data(Qt::UserRole).toString()):studyScope.codes.contains(item->text()));
        item->setCheckState(on?Qt::Checked:Qt::Unchecked);item->setToolTip(item->text());
    }
    auto work=new QVBoxLayout;split->addLayout(work,1);
    auto bar=new QHBoxLayout;work->addLayout(bar);
    auto buttons=new QHBoxLayout;work->addLayout(buttons);
    auto start=new QDateEdit(QDate::currentDate().addYears(-2));auto end=new QDateEdit(QDate::currentDate());
    for(auto d:{start,end}){d->setCalendarPopup(true);d->setDisplayFormat("yyyy-MM-dd");bar->addWidget(d);}
    auto sex=new QComboBox;sex->addItems({"全部","男","女","未知"});bar->addWidget(sex);
    auto low=new QSpinBox;auto high=new QSpinBox;
    bar->addWidget(new QLabel("年龄"));
    for(auto spin:{low,high}){spin->setRange(0,120);bar->addWidget(spin);}high->setValue(120);
    if(studyScope.start.isValid()){
        start->setDate(studyScope.start);end->setDate(studyScope.end);
        sex->setCurrentText(studyScope.sex);low->setValue(studyScope.low);high->setValue(studyScope.high);
    }
    auto summary=new QLabel;summary->setObjectName("sub");summary->setWordWrap(true);buttons->addWidget(summary,1);
    auto output=grid(fields);output->setColumnWidth(1,144);
    for(int i:{0,2,3,4,5,6,7})output->setColumnWidth(i,92);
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
        for(int i=0;i<hospitals->count();++i)if(hospitals->item(i)->checkState()==Qt::Checked)
            f.sites<<hospitals->item(i)->data(Qt::UserRole).toString();
        for(int i=0;i<scales->count();++i)if(scales->item(i)->checkState()==Qt::Checked)
            f.codes<<scales->item(i)->text();
        return f;
    };
    auto download=new QPushButton("导出当前结果");download->setObjectName("primary");
    head->addWidget(download);
    auto query=new QPushButton("查询");buttons->addWidget(query);
    auto invalidate=[=]{
        auto f=filters();bool ready=!f.sites.isEmpty() && !f.codes.isEmpty() && f.start<=f.end && f.low<=f.high;
        query->setEnabled(ready);
        download->setEnabled(false);
        output->setRowCount(0);stats->setRowCount(0);distribution->clear();
        summary->setText(ready?"筛选条件已改变，请重新查询后导出。":
            f.sites.isEmpty()?"请至少勾选一家机构":f.codes.isEmpty()?"请至少勾选一套量表":"请核对起止日期和年龄范围");
    };
    for(auto list:{hospitals,scales})QObject::connect(list,&QListWidget::itemChanged,w,invalidate);
    for(auto d:{start,end})QObject::connect(d,&QDateEdit::dateChanged,w,invalidate);
    for(auto spin:{low,high})QObject::connect(spin,&QSpinBox::valueChanged,w,invalidate);
    QObject::connect(sex,&QComboBox::currentIndexChanged,w,invalidate);
    auto refresh=[=,&studyScope]{
        download->setEnabled(false);
        output->setRowCount(0);stats->setRowCount(0);summary->clear();distribution->clear();
        const auto applied=filters();
        auto rows=queryStudy(applied);studyScope=applied;fill(output,rows);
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
        download->setEnabled(!rows.isEmpty());
        for(int i=0;i<stats->rowCount();++i)if(stats->item(i,0)->text().startsWith("ESS /")){stats->selectRow(i);break;}
        summary->setText(QString("去标识化结果    %1 人    %2 份有效记录    %3 组量表版本").arg(patients.size()).arg(rows.size()).arg(counts.size()));
    };
    QObject::connect(query,&QPushButton::clicked,w,[=]{guard(w,refresh);});
    QObject::connect(download,&QPushButton::clicked,w,[=]{guard(w,[=]{
        const auto applied=filters();
        QDialog dialog(w);dialog.setWindowTitle("选择研究导出字段");auto layout=new QVBoxLayout(&dialog);
        auto scope=new QLabel(summary->text()+"\n"+applied.start.toString(Qt::ISODate)+" 至 "+applied.end.toString(Qt::ISODate)+
            QString(" · %1 家机构 · %2 套量表").arg(applied.sites.size()).arg(applied.codes.size()));
        scope->setTextFormat(Qt::PlainText);
        scope->setText(scope->text()+"\n机构  "+applied.sites.join("、")+"\n量表  "+applied.codes.join("、")+
            QString("\n性别  %1     年龄  %2 至 %3 岁").arg(applied.sex).arg(applied.low).arg(applied.high));
        scope->setWordWrap(true);layout->addWidget(scope);dialog.resize(490,550);
        QList<QCheckBox*> boxes;for(auto field:fields){auto b=new QCheckBox(field);b->setChecked(true);boxes<<b;layout->addWidget(b);}
        auto csv=action(layout,"导出 CSV",[&]{
            QList<int> cols;for(int i=0;i<boxes.size();++i)if(boxes[i]->isChecked())cols<<i;
            auto file=QFileDialog::getSaveFileName(&dialog,"科研数据","study.csv","CSV (*.csv)");
            if(file.isEmpty())return;
            exportStudy(applied,cols,file);dialog.accept();Notice::toast(w,"当前查询结果已导出");
        },true);
        for(auto b:boxes)QObject::connect(b,&QCheckBox::toggled,&dialog,[&]{
            csv->setEnabled(std::any_of(boxes.cbegin(),boxes.cend(),[](auto b){return b->isChecked();}));
        });
        dialog.exec();
    });});
    invalidate();if(query->isEnabled())refresh();
}
void backups(QWidget *w,QVBoxLayout *body,QHBoxLayout *head){
    check(admin());
    auto latest=new QLabel;latest->setObjectName("sub");body->addWidget(latest);
    auto tip=new QLabel("备份包含账号、患者记录及权限，须妥善保管。恢复前将自动备份当前库，恢复后需重新登录。");
    tip->setWordWrap(true);tip->setObjectName("hint");body->addWidget(tip);
    auto table=grid({"备份时间","类型","文件大小","文件标识"});
    table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);body->addWidget(table,1);
    auto path=new QLabel(Snapshots::directory());path->setTextFormat(Qt::PlainText);
    path->setTextInteractionFlags(Qt::TextSelectableByMouse);path->setWordWrap(true);body->addWidget(path);
    auto bottom=new QHBoxLayout;body->addLayout(bottom);bottom->addStretch();
    auto restore=action(bottom,"恢复所选备份…",[=]{
        if(!table->selectionModel()->hasSelection())return;
        auto item=table->item(table->currentRow(),0);
        auto name=item->data(Qt::UserRole).toString();
        if(Notice::question(w,"确认恢复","将恢复 "+item->text()+" 的备份。\n当前库会先自动备份，所有数据、账号及权限将回退。继续？",
            QMessageBox::Yes|QMessageBox::No,QMessageBox::No)!=QMessageBox::Yes)return;
        for(auto thread:w->window()->findChildren<QThread*>())
            if(dynamic_cast<QualityScan*>(thread) && thread->isRunning())throw QString("正在检查数据，请在质控完成后恢复备份");
        Snapshots::restore(name);
        Notice::information(w,"恢复完成","已保留恢复前的备份。请重新登录。");
        QCoreApplication::exit(42);
    });
    QObject::connect(table,&QTableWidget::itemSelectionChanged,w,[=]{restore->setEnabled(table->selectionModel()->hasSelection());});
    auto reload=[=]{
        auto names=Snapshots::names();Matrix rows;
        for(auto name:names){
            auto stamp=QDateTime::fromString(name.mid(3,19),"yyyyMMdd-HHmmss-zzz");
            auto size=QFileInfo(QDir(path->text()).filePath(name)).size();
            rows<<QStringList{stamp.isValid()?stamp.toString("yyyy-MM-dd HH:mm:ss.zzz"):name.left(22),
                name.contains("-before-")?"恢复前自动备份":"手动备份",QLocale().formattedDataSize(size),name.right(19).left(12)};
        }
        fill(table,rows);table->clearSelection();restore->setEnabled(false);
        for(int i=0;i<names.size();++i){
            table->item(i,0)->setData(Qt::UserRole,names[i]);table->item(i,3)->setToolTip(names[i]);
        }
        latest->setText(rows.isEmpty()?"本库暂无备份":QString("最近备份  %1    ·    共 %2 份").arg(rows.first().first()).arg(rows.size()));
    };
    action(head,"刷新",reload);
    action(head,"立即备份",[=]{Snapshots::save();reload();Notice::toast(w,"备份已完成并通过完整性检查");},true);
    reload();
}
void auditPage(QWidget *w,QVBoxLayout *body){
    auto controls=new QHBoxLayout;body->addLayout(controls);
    auto search=new QLineEdit;search->setPlaceholderText("搜索全部审计记录");search->setMaximumWidth(320);
    auto count=new QLabel;
    controls->addWidget(search);controls->addWidget(count);controls->addStretch();
    auto prev=new QPushButton("上一页"),next=new QPushButton("下一页");
    controls->addWidget(prev);controls->addWidget(next);
    auto view=grid({"操作时间","操作人","操作","对象","变更前","变更后","原因"});
    view->setColumnWidth(0,196);body->addWidget(view,1);
    auto detail=new QPlainTextEdit;detail->setReadOnly(true);detail->setMaximumHeight(130);
    body->addWidget(detail);
    QObject::connect(view,&QTableWidget::itemSelectionChanged,w,[=]{
        const auto rows=view->selectionModel()->selectedRows();
        if(rows.isEmpty()){detail->clear();return;}
        QStringList lines;
        for(int col=0;col<view->columnCount();++col){
            auto cell=view->item(rows.first().row(),col);
            if(cell)lines<<view->horizontalHeaderItem(col)->text()+"   "+cell->text();
        }
        detail->setPlainText(lines.join("\n"));
    });
    auto load=[=](int offset){
        guard(w,[=]{
            check(admin());
            constexpr int size=100;
            const QString fields="strftime('%Y-%m-%d %H:%M:%S',at,'localtime'),actor,action,target,beforeValue,afterValue,reason";
            QString from=" FROM audit_events";
            QVariantList args;
            if(!search->text().isEmpty()){
                QStringList conditions;
                for(auto col:QStringList{"strftime('%Y-%m-%d %H:%M:%S',at,'localtime')","actor","action","target","beforeValue","afterValue","reason"}){
                    conditions<<"instr(lower("+col+"),lower(?))>0";args<<search->text();
                }
                from+=" WHERE "+conditions.join(" OR ");
            }
            auto total=run("SELECT count(*)"+from,args);
            if(!total.next())throw QString("无法统计审计记录");
            const int n=total.value(0).toInt();
            const int start=qBound(0,offset,qMax(0,(n-1)/size*size));
            args<<size<<start;
            auto q=run("SELECT "+fields+from+" ORDER BY id DESC LIMIT ? OFFSET ?",args);
            Matrix rows;
            while(q.next()){
                QStringList line;for(int i=0;i<7;++i)line<<q.value(i).toString();rows<<line;
            }
            view->clearSelection();detail->clear();fill(view,rows);view->scrollToTop();
            view->setProperty("offset",start);
            count->setText(n?QString("%1–%2 / 共 %3 条").arg(start+1).arg(start+rows.size()).arg(n):
                search->text().isEmpty()?QString("暂无审计记录"):QString("没有匹配的审计记录"));
            prev->setEnabled(start>0);next->setEnabled(start+size<n);
        });
    };
    auto debounce=new QTimer(w);debounce->setSingleShot(true);debounce->setInterval(200);
    QObject::connect(search,&QLineEdit::textChanged,w,[=]{debounce->start();});
    QObject::connect(debounce,&QTimer::timeout,w,[=]{load(0);});
    QObject::connect(search,&QLineEdit::returnPressed,w,[=]{debounce->stop();load(0);});
    QObject::connect(prev,&QPushButton::clicked,w,[=]{load(view->property("offset").toInt()-100);});
    QObject::connect(next,&QPushButton::clicked,w,[=]{load(view->property("offset").toInt()+100);});
    action(controls,"刷新",[=]{debounce->stop();load(0);});
    load(0);
}
void manage(QWidget *w,QVBoxLayout *body,int index){
    check(admin());
    auto tabs=new QTabBar(w);tabs->setExpanding(false);tabs->setDrawBase(false);
    tabs->addTab("用户列表");tabs->addTab("跨院授权");tabs->setVisible(index==14);
    auto grantHelp=new QLabel("显示每个账号的跨院访问范围和到期日。点击授权可新增或撤销访问。",w);
    grantHelp->setObjectName("hint");grantHelp->hide();
    if(index==14){body->addWidget(tabs);body->addWidget(grantHelp);}
    auto controls=new QHBoxLayout;body->addLayout(controls);
    auto roleFilter=new QComboBox(w);roleFilter->addItem("全部角色");roleFilter->addItems(roles);
    auto stateFilter=new QComboBox(w);stateFilter->addItems({"全部状态","启用","停用"});
    roleFilter->setVisible(index==14);stateFilter->setVisible(index==14);
    auto filter=new QLineEdit;filter->setPlaceholderText("按当前表格内容搜索");filter->setMaximumWidth(240);
    controls->addWidget(filter);
    auto info=new QLabel;controls->addWidget(info);controls->addStretch();
    if(index==14){
        filter->setPlaceholderText("搜索姓名或账号");filter->setMaximumWidth(320);
        controls->addWidget(roleFilter);controls->addWidget(stateFilter);
    }
    QMap<int,QStringList> headers{
        {12,{"级别","机构","记录 / 答卷","量表","字段","问题","复核"}},
        {13,{"编号","机构名称","科室","患者数","人员数"}},
        {14,{"账号","姓名","角色","所属机构","科室","状态","跨院授权及到期日","操作"}},
        {16,{"量表","版本","状态","定义 SHA-256","历史评估数"}}};
    auto view=grid(headers[index]);body->addWidget(view,1);
    auto detail=new QPlainTextEdit;detail->setReadOnly(true);detail->setMaximumHeight(130);body->addWidget(detail);
    auto edit=new QPushButton("编辑",w), grant=new QPushButton("授权",w), toggle=new QPushButton("启用 / 停用",w);
    for(auto b:{edit,grant,toggle})b->hide();
    if(index==14){
        view->setHorizontalHeaderLabels({"账号","用户","角色","所属机构","科室","状态","跨院授权及到期日","操作"});
        view->hideColumn(0);view->hideColumn(4);view->hideColumn(6);detail->hide();
        view->horizontalHeader()->setStretchLastSection(false);
        view->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
        view->horizontalHeader()->setMinimumSectionSize(108);
        view->verticalHeader()->setDefaultSectionSize(62);
        view->setItemDelegateForColumn(1,new IdentityDelegate(view));
        view->horizontalHeader()->moveSection(3,2);
    }
    auto summary=new QLabel(w);summary->setTextFormat(Qt::PlainText);summary->hide();
    auto scan=index==12?new QualityScan(w):nullptr;
    auto rerun=index==12?new QPushButton("重新检查"):nullptr;
    auto verdict=new QLabel(w);verdict->hide();
    if(scan){
        auto head=static_cast<QHBoxLayout*>(body->itemAt(0)->layout());
        head->addWidget(rerun);
        verdict->setObjectName("name");verdict->show();
        body->insertWidget(1,verdict);
        summary->setObjectName("hint");summary->setWordWrap(true);
        body->insertWidget(2,summary);
        filter->setPlaceholderText("搜索质控问题");
    }
    auto apply=[=]{
        int count=0;
        for(int r=0;r<view->rowCount();++r){
            bool found=false;
            for(int i=0;i<view->columnCount();++i)if(view->item(r,i) && view->item(r,i)->text().contains(filter->text(),Qt::CaseInsensitive))found=true;
            if(index==14){
                if(roleFilter->currentIndex() && roleFilter->currentText()!=view->item(r,2)->text())found=false;
                if(stateFilter->currentIndex() && stateFilter->currentText()!=view->item(r,5)->text())found=false;
            }
            view->setRowHidden(r,!found);if(found)++count;
        }
        if(scan && view->rowCount()){
            info->setText(count?QString("显示 %1 / %2 项").arg(count).arg(view->rowCount()):QString("没有匹配的问题"));
            detail->setVisible(count>0);
        }
        if(view->currentRow()>=0 && view->isRowHidden(view->currentRow()))view->clearSelection();
        if(index==14){
            info->setText(QString("共 %1 位用户").arg(count));
            view->setColumnHidden(6,!tabs->currentIndex());
            const bool grants=tabs->currentIndex()==1;
            grantHelp->setVisible(grants);
            view->setColumnHidden(5,grants);view->setColumnHidden(2,grants);
            if(!grants)view->verticalHeader()->setDefaultSectionSize(62);
            if(grants && !view->property("grantSizing").toBool())view->resizeRowsToContents();
            view->setProperty("grantSizing",grants);
            for(int i=0;i<view->rowCount();++i)if(view->rowHeight(i)<62 && !view->isRowHidden(i))view->setRowHeight(i,62);
        }
    };
    auto reload=[=]{
        check(admin());Matrix rows;
        view->clearSelection();detail->clear();
        if(scan){
            if(!rerun->isEnabled())return;
            rerun->setEnabled(false);
            w->setProperty("qualityAnswerCount",QVariant());
            filter->clear();filter->hide();info->hide();view->hide();detail->hide();
            view->setRowCount(0);
            verdict->setText("正在检查全部机构的数据…");
            summary->setText("正在核对答卷内容、记录关联和公共数据。可以先切换到其他页面。");
            summary->show();
            scan->start();
            return;
        }else{
            static const QMap<int,QString> sql{
                {13,"SELECT hospitalId,name,(SELECT group_concat(name,' / ') FROM departments WHERE site=hospitalId),(SELECT count(*) FROM patients p WHERE p.hospitalId=h.hospitalId),(SELECT count(*) FROM accounts WHERE site=h.hospitalId) FROM hospitals h ORDER BY hospitalId"},
                {14,"SELECT a.login,display,role,h.name,d.name,CASE enabled WHEN 1 THEN '启用' ELSE '停用' END,(SELECT group_concat(coalesce(h2.name,g.site)||' · '||g.untilDay||CASE WHEN g.untilDay<date('now','localtime') THEN ' 已过期' ELSE ' 到期' END,char(10)) FROM site_grants g LEFT JOIN hospitals h2 ON h2.hospitalId=g.site WHERE g.login=a.login) FROM accounts a JOIN hospitals h ON a.site=h.hospitalId LEFT JOIN departments d ON d.id=a.department ORDER BY a.site,role"},
                {16,"SELECT code,version,CASE enabled WHEN 1 THEN '启用' ELSE '停用' END,digest,(SELECT count(*) FROM assessments WHERE scaleCode=code AND scaleVersion=version) FROM catalog_versions ORDER BY code"}};
            auto q=run(sql[index]);
            while(q.next()){
                QStringList line;for(int i=0;i<q.record().count();++i)line<<q.value(i).toString();rows<<line;
            }
            info->setText(rows.isEmpty()?QStringLiteral("暂无记录"):QString("共 %1 条").arg(rows.size()));
        }
        if(index==14)for(auto &r:rows){if(r[6].isEmpty())r[6]="未授权";r<<QString();}
        fill(view,rows);
        if(index==14){
            view->clearSelection();
            for(int i=0;i<rows.size();++i){
                const auto &r=rows.at(i);
                auto name=view->item(i,1);name->setData(Qt::UserRole+4,true);name->setData(Qt::UserRole+3,r[0]+(r[0]==login?" · 当前账号":""));
                name->setToolTip(r[1]+" · "+r[0]+"\n"+r[3]+" "+r[4]);
                view->item(i,5)->setIcon(QIcon([&]{
                    QPixmap dot(16,16);dot.fill(Qt::transparent);QPainter p(&dot);p.setRenderHint(QPainter::Antialiasing);
                    p.setPen(Qt::NoPen);p.setBrush(QColor(r[5]=="启用"?"#1a973f":"#949ba5"));p.drawEllipse(3,3,10,10);return dot;
                }()));
                view->item(i,5)->setForeground(QColor(r[5]=="启用"?"#126a4b":"#636971"));
                auto cell=new QWidget;auto buttons=new QHBoxLayout(cell);buttons->setContentsMargins(2,0,2,0);
                auto main=new QPushButton(tabs->currentIndex()?"授权":"编辑");main->setObjectName("link");
                auto more=new QPushButton("···");more->setObjectName("link");more->setAccessibleName(r[0]+" 更多操作");
                buttons->addWidget(main);buttons->addWidget(more);buttons->addStretch();view->setCellWidget(i,7,cell);
                auto sync=[=]{main->setText(tabs->currentIndex()?"授权":"编辑");main->setEnabled(tabs->currentIndex() || r[0]!=login);
                    main->setToolTip(main->isEnabled()?QString():"当前账号不能修改自身资料或角色，请由其他管理员操作");};
                QObject::connect(tabs,&QTabBar::currentChanged,cell,sync);sync();
                QObject::connect(main,&QPushButton::clicked,cell,[=]{view->selectRow(i);(tabs->currentIndex()?grant:edit)->click();});
                QObject::connect(more,&QPushButton::clicked,cell,[=]{
                    view->selectRow(i);QMenu menu;
                    auto show=menu.addAction("用户详情");
                    auto auth=tabs->currentIndex()?nullptr:menu.addAction("跨院授权");
                    auto state=menu.addAction(r[5]=="启用"?"停用账号":"启用账号");state->setEnabled(r[0]!=login);if(r[0]==login)state->setText("当前账号不可停用");
                    auto chosen=menu.exec(more->mapToGlobal(QPoint(0,more->height())));
                    if(chosen && chosen==auth)grant->click();
                    else if(chosen==state)toggle->click();
                    else if(chosen==show)Notice::information(w,"用户详情",r[1]+" · "+r[0]+"\n"+r[2]+" · "+r[5]+"\n"+r[3]+" "+r[4]+"\n跨院授权  "+(r[6].isEmpty()?"无":r[6]));
                });
            }
        }
        apply();
    };
    auto selectedRow=[=]{
        const auto rows=view->selectionModel()->selectedRows();
        return rows.isEmpty() || view->isRowHidden(rows.first().row()) ? -1 : rows.first().row();
    };
    auto rowAction=[=](QString title,std::function<void()> fn){
        auto b=action(controls,title,fn);
        if(scan)b->hide();
        auto sync=[=]{b->setEnabled(selectedRow()>=0);if(scan)b->setVisible(view->rowCount()>0 && rerun->isEnabled());};
        QObject::connect(view,&QTableWidget::itemSelectionChanged,b,sync);sync();
    };
    auto selection=[=]{
        int r=selectedRow();if(r<0)throw QString("请先选择记录");
        QStringList values;for(int i=0;i<view->columnCount();++i)values<<view->item(r,i)->text();
        return values;
    };
    QObject::connect(view,&QTableWidget::itemSelectionChanged,w,[=]{
        int r=selectedRow();if(r<0){detail->clear();return;}
        QStringList lines;for(int i=0;i<view->columnCount();++i)if(view->item(r,i))lines<<view->horizontalHeaderItem(i)->text()+"   "+view->item(r,i)->text();
        detail->setPlainText(lines.join("\n"));
    });
    QObject::connect(filter,&QLineEdit::textChanged,w,apply);
    for(auto box:{roleFilter,stateFilter})QObject::connect(box,&QComboBox::currentIndexChanged,w,apply);
    QObject::connect(tabs,&QTabBar::currentChanged,w,apply);
    auto change=[=](std::function<void()> fn){mutate([&]{check(admin());fn();});reload();Notice::toast(w,"更改已保存");};
    if(index==13){
        action(controls,"新增机构",[=]{
            auto code=QInputDialog::getText(w,"新增机构","机构编码");if(code.trimmed().isEmpty())return;
            auto name=QInputDialog::getText(w,"新增机构","机构名称");if(name.trimmed().isEmpty())return;
            change([&]{run("INSERT INTO hospitals VALUES(?,?)",{code,name});audit(code,"新增机构",{},name);});
        },true);
        for(bool dept:{false,true})rowAction(dept?"新增科室":"修改名称",[=]{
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
                auto home=run("SELECT site FROM accounts WHERE login=?",{row[0]});
                if(!home.next())throw QString("账号已失效，请刷新用户列表");
                const auto homeId=home.value(0).toString();
                auto grants=run("SELECT site,untilDay FROM site_grants WHERE login=?",{row[0]});
                QHash<QString,QDate> granted;
                while(grants.next())granted.insert(grants.value(0).toString(),grants.value(1).toDate());
                if(!granted.contains(homeId))site->removeItem(site->findData(homeId));
                if(!site->count())throw QString("当前没有可供跨院授权的其他机构");
                auto status=new QLabel;layout->addRow("当前权限",status);
                QPushButton *give=nullptr,*remove=nullptr;
                auto date=new QDateEdit(QDate::currentDate().addMonths(3));date->setMinimumDate(QDate::currentDate());date->setCalendarPopup(true);
                layout->addRow("授权至",date);auto buttons=new QHBoxLayout;layout->addRow(buttons);
                for(bool revoke:{false,true})(revoke?remove:give)=action(buttons,revoke?"撤销授权":"授予访问",[&,revoke]{
                    auto target=site->currentData().toString();
                    if(revoke && Notice::question(&dialog,"撤销授权","确认撤销 "+row[0]+" 对 "+site->currentText()+" 的访问权限？")!=QMessageBox::Yes)return;
                    change([&]{
                        if(revoke)run("DELETE FROM site_grants WHERE login=? AND site=?",{row[0],target});
                        else run("INSERT OR REPLACE INTO site_grants VALUES(?,?,?)",{row[0],target,date->date().toString(Qt::ISODate)});
                        audit(row[0],revoke?"撤销授权":"跨院授权",row[6],target+" "+date->date().toString(Qt::ISODate));
                    });dialog.accept();
                });
                auto updateGrant=[=](int){
                    auto id=site->currentData().toString();
                    auto until=granted.value(id);
                    date->setDate(until>=QDate::currentDate()?until:QDate::currentDate().addMonths(3));
                    status->setText(id==homeId?"所属机构，自带访问权限":!granted.contains(id)?"未授权":
                        (until<QDate::currentDate()?"已过期  ":"有效至  ")+until.toString(Qt::ISODate));
                    remove->setEnabled(granted.contains(id));
                    remove->setToolTip(granted.contains(id)?"":"当前机构没有可撤销的授权");
                    give->setText(granted.contains(id)?"更新期限":"授予访问");
                };
                auto enableGrant=[=]{
                    const auto id=site->currentData().toString();
                    give->setEnabled(id!=homeId && date->date()!=granted.value(id));
                    give->setToolTip(give->isEnabled()?"":"请选择新的授权期限或其他机构");
                };
                QObject::connect(site,&QComboBox::currentIndexChanged,&dialog,updateGrant);
                QObject::connect(site,&QComboBox::currentIndexChanged,&dialog,enableGrant);
                QObject::connect(date,&QDateEdit::dateChanged,&dialog,enableGrant);
                updateGrant(site->currentIndex());enableGrant();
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
                auto accountSite=run("SELECT site,department FROM accounts WHERE login=?",{row[0]});
                if(!accountSite.next())throw QString("账号已失效，请刷新用户列表");
                const int home=site->findData(accountSite.value(0));
                if(home<0)throw QString("所属机构已变更，请刷新用户列表");
                site->setCurrentIndex(home);
                dep->setCurrentIndex(qMax(0,dep->findData(accountSite.value(1))));
                pass->setPlaceholderText("留空保留密码");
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
        auto heading=static_cast<QHBoxLayout*>(body->itemAt(0)->layout());
        action(heading,"＋ 新建用户",[=]{form(true,false);},true);
        QObject::connect(edit,&QPushButton::clicked,w,[=]{guard(w,[=]{form(false,false);});});
        QObject::connect(grant,&QPushButton::clicked,w,[=]{guard(w,[=]{form(false,true);});});
    }
    auto changeState=[=]{
        auto row=selection();check(index!=14 || row[0]!=login);
        auto reason=QInputDialog::getText(w,"状态变更","变更原因");if(reason.trimmed().isEmpty())return;
        change([&]{
            auto state=row[index==14?5:2];int enabled=state=="启用"?0:1;
            if(index==14)run("UPDATE accounts SET enabled=? WHERE login=?",{enabled,row[0]});
            else run("UPDATE catalog_versions SET enabled=? WHERE code=? AND version=?",{enabled,row[0],row[1]});
            audit(row[0],index==14?"用户状态":"版本状态",state,enabled?"启用":"停用",reason);
        });
    };
    if(index==14)QObject::connect(toggle,&QPushButton::clicked,w,[=]{guard(w,changeState);});
    if(index==16)rowAction("启用 / 停用",changeState);
    if(index==12)rowAction("记录复核意见",[=]{
        auto row=selection();row.removeLast();
        auto note=QInputDialog::getText(w,"质量复核","意见");if(note.trimmed().isEmpty())return;
        change([&]{run("INSERT OR REPLACE INTO qc_notes VALUES(?,?,?,?)",{row.join("|"),login,QDateTime::currentDateTimeUtc().toString(Qt::ISODate),note});audit(row[2],"质控复核",{},note);});
    });
    if(scan){
        auto list=new QWidget;auto checks=new QGridLayout(list);
        checks->setContentsMargins(0,12,0,10);checks->setHorizontalSpacing(28);checks->setVerticalSpacing(16);
        checks->setColumnStretch(1,1);
        const QStringList names{"答卷内容","记录关联","外键完整性","同日复测","公共数据"};
        const QStringList descriptions{"必填项、字段类型、版本与分值","患者、机构、访视与量表是否对应","引用的记录是否存在","同一患者同一天重复提交的相同量表","统一数据字典及 9 类公共校验"};
        QList<QLabel*> values;
        for(int i=0;i<names.size();++i){
            auto title=new QLabel(names[i]);title->setObjectName("sub");
            auto desc=new QLabel(descriptions[i]);desc->setObjectName("hint");desc->setWordWrap(true);
            auto value=new QLabel;values<<value;
            checks->addWidget(title,i,0);checks->addWidget(desc,i,1);checks->addWidget(value,i,2,Qt::AlignRight);
        }
        body->insertWidget(3,list);list->hide();
        auto space=new QWidget;body->addWidget(space,1);
        QObject::connect(rerun,&QPushButton::clicked,w,[=]{guard(w,reload);});
        QObject::connect(scan,&QThread::started,w,[=]{list->hide();space->show();});
        QObject::connect(scan,&QThread::finished,w,[=]{
            const auto &result=scan->result;
            rerun->setEnabled(true);
            if(!admin() || !result.error.isEmpty()){
                verdict->setText("检查未完成");
                summary->setText(admin()?result.error:QString("当前账号已无质控权限"));
                return;
            }
            auto n=result.issues.size();
            verdict->setText(n?QString("发现 %1 项问题，请逐项复核").arg(n):
                result.answers?QString("检查完成，未发现质控问题"):QString("检查完成，暂无可检查的本地答卷"));
            summary->setText(QString("全部机构    ·    已检查 %1 份本地答卷    ·    完成时间 %2")
                .arg(result.answers).arg(QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm:ss")));
            for(int i=0;i<values.size();++i){
                int count=result.counts.at(i);
                values[i]->setText(count?QString("发现 %1 项").arg(count):
                    (!i && !result.answers)?QString("无答卷"):QString("未发现问题"));
                values[i]->setStyleSheet(count?"color:#994100":"color:#00695f");
            }
            list->show();space->setVisible(!n);
            if(n){
                filter->show();info->show();view->show();detail->show();
                fill(view,result.issues);apply();
            }
            w->setProperty("qualityAnswerCount",result.answers);
        });
    }else action(controls,"刷新",reload);
    if(index==16)view->setColumnWidth(3,430);
    if(index==13)view->setColumnWidth(2,300);

    reload();
}
}
QWidget *page(int index,Filters &studyScope){
    auto w=new QWidget;auto body=new QVBoxLayout(w);body->setContentsMargins(32,28,32,18);body->setSpacing(14);
    guard(w,[&]{
        if(index==11){overview(w,body);return;}
        auto head=new QHBoxLayout;body->addLayout(head);
        auto title=new QLabel(QStringList{"数据质控","医院与科室","用户与权限","操作审计","量表版本","数据探索","备份与恢复"}.at(index-12));
        title->setObjectName("heading");head->addWidget(title,1);
        if(index==17)research(w,body,head,studyScope);
        else if(index==15)auditPage(w,body);
        else if(index==18)backups(w,body,head);
        else manage(w,body,index);
    });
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
    auto quality=[]{
        check(admin());
        auto conn=QSqlDatabase::database("adscale");
        if(!conn.transaction())throw conn.lastError().text();
        auto cleanup=qScopeGuard([&]{conn.rollback();});
        return inspectQuality(conn).issues;
    };
    auto issues=quality();
    if(!issues.isEmpty())throw issues.first().join("/");
    auto db=QSqlDatabase::database("adscale");
    expect(db.transaction(),"质控测试事务");
    run("UPDATE assessments SET answers='{}' WHERE rowid=(SELECT min(rowid) FROM assessments WHERE scaleCode='ESS')");
    expect(!inspectQuality(db).issues.isEmpty(),"空答卷检出");db.rollback();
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
