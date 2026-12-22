#include "storage/assessmentvalidation.h"
#include "storage/database.h"
#include "storage/recordservice.h"
#include "reports/reportservice.h"
#include <QCoreApplication>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSqlDatabase>
#include <QTemporaryDir>
#include <QSqlQuery>
#include "storage/unified/writer.h"
#include <stdexcept>
using namespace AdScale;
namespace {
void expect(bool ok, const char* message) { if (!ok) throw std::runtime_error(message); }
template<class T> T require(const Result<T>& result) {
    if (!result.ok() || !result.data) throw std::runtime_error(result.message.toStdString());
    return *result.data;
}
QJsonObject read(const QString& path) {
    QFile file(path); expect(file.open(QIODevice::ReadOnly), "cannot read fixture");
    return QJsonDocument::fromJson(file.readAll()).object();
}
QJsonObject validAnswers(const QString& code) {
    const auto fields=read(":/storage/scales/"+code.toLower()+"-1.0.json").value("fields").toArray();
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
    return result;
}
QJsonObject validate(const QString& code,const QJsonObject& answers,SaveMode mode=SaveMode::Draft) {
    return require(validateAssessmentAnswers(code,"1.0",answers,mode));
}
void invalid(const QString& code,const QJsonObject& answers,const QString& field,SaveMode mode=SaveMode::Draft) {
    const auto r=validateAssessmentAnswers(code,"1.0",answers,mode);
    expect(r.code==ErrorCode::ValidationError&&!r.data,"invalid answer accepted");
    bool found=false;for(const auto& e:r.fieldErrors)found=found||e.field=="answers."+field;
    if(!found)qCritical()<<code<<field<<r.message;
    expect(found,"wrong error field");
}
void rules() {
    invalid("SCD",{{"A2",true}},"A2");
    invalid("SCD",{{"A2","65"}},"A2");
    invalid("SCD",{{"A2",65.5}},"A2");
    invalid("SCD",{{"A2",121}},"A2");
    invalid("SCD",{{"A4",165.55}},"A4");
    expect(validate("SCD",{{"A4",165.5}}).value("A4")==165.5,"decimal height lost");
    invalid("SCD",{{"A1",1}},"A1");
    invalid("SCD",{{"A1","3"}},"A1");
    invalid("SCD",{{"A9.1",1}},"A9.1");
    invalid("SCD",{{"A9.1","2"},{"A9.2",QStringLiteral("①,②")}},"A9.2");
    invalid("SCD",{{"A9.1","2"},{"A9.2",QJsonArray{QStringLiteral("①"),QStringLiteral("①")}}},"A9.2");
    invalid("SCD",{{"A9.1","2"},{"A9.2",QJsonArray{"1","6"}}},"A9.2");
    const QJsonArray choices{QStringLiteral("①"),QStringLiteral("②")};
    expect(validate("SCD",{{"A9.1","2"},{"A9.2",choices}}).value("A9.2")==QJsonArray{"1","2"},"multiple choices lost");
    invalid("SCD",{{"P02","123"}},"P02");
    invalid("SCD",{{"PHONE1","1234567890x"}},"PHONE1");
    invalid("SCD",{{"P01","  "}},"P01");
    invalid("SCD",{{"P03",QString(201,QChar('x'))}},"P03");
    invalid("SCD",{{"A3","2025-02-29"}},"A3");
    invalid("SCD",{{"K01","2026-1-1"}},"K01");
    expect(validate("SCD",{{"K01","2035-01-01"}}).value("K01")=="2035-01-01","future followup date rejected");
    expect(validate("SCD",{{"B1","2"},{"B1.1",-5}}).value("B1.1").isNull(),"inactive child not cleared");
    invalid("SCD",{{"B1","1"},{"B1.1",-1}},"B1.1");
    const auto cleared=validate("SCD",{{"C1","2"},{"C1.3","1"},{"C1.4",5}});
    expect(cleared.value("C1.3").isNull()&&cleared.value("C1.4").isNull(),"nested children retained");
    expect(validate("SCD",{{"C1","1"},{"C1.3","1"},{"C1.4",0}}).value("C1.4")==0,"active zero lost");
    invalid("SCD",{},"P01",SaveMode::Submit);
    auto faq=validAnswers("FAQ"); faq["1"]="NA";faq["2"]=0;
    const auto saved=validate("FAQ",faq,SaveMode::Submit);
    expect(saved.value("1")=="NA"&&saved.value("2")==0&&saved.value("S01").isNull(),"NA/zero/null confused");
    invalid("FAQ",{{"1","0"}},"1"); invalid("FAQ",{{"1","na"}},"1");
    invalid("MMSE",{{"2.1","NA"}},"2.1");
    invalid("ECOG",{{"1",0}},"1"); invalid("ECOG",{{"MEAN",4.1}},"MEAN");
    expect(validate("ECOG",{{"MEAN",1.25}}).value("MEAN")==1.25,"manual mean rounded");
    invalid("CDR",{{"1",1.5}},"1"); invalid("CDR",{{"GLOBAL",2.5}},"GLOBAL");
    expect(validate("CDR",{{"1",0.5},{"SB",1.5}}).value("SB")==1.5,"CDR decimals lost");
    invalid("STT",{{"A_SECONDS",-0.1}},"A_SECONDS");
    invalid("STT",{{"A_SECONDS",120.5}},"A_SECONDS");
    invalid("PSQI",{{"2",1441}},"2");
    invalid("PSQI",{{"4",24.1}},"4");
    invalid("PSQI",{{"4",0.0001}},"4");
    invalid("ADASCOG",{{"S01",75.01}},"S01");
    invalid("ADASCOG",{{"7",3.333}},"7");
    invalid("MES",{{"S01",80.5}},"S01");
    invalid("CDR",{{"SB",1.25}},"SB");
    invalid("SCDQ9",{{"D_SCORE",3.15}},"D_SCORE");
    expect(validate("ADASCOG",{{"S01",75}}).value("S01")==75,"public maximum rejected");
    invalid("MES",{{"S01",100.1}},"S01");
    expect(validate("MES",{{"S01",100}}).value("S01")==100,"MES confirmed maximum rejected");
    invalid("HAMD17",{{"F9.4",3}},"F9.4");
    invalid("AVLTH",{{"N6",13}},"N6");
    expect(validate("AVLTH",{{"N7",24}}).value("N7")==24,"recognition maximum rejected");
    invalid("ADASCOG",{{"2",1.5}},"2");
    expect(validate("ADASCOG",{{"1",1.33},{"7",3.33}}).value("7")==3.33,"manual averages changed");
    auto npi=validAnswers("NPI");npi["1.present"]=1;
    invalid("NPI",npi,"1.frequency",SaveMode::Submit);
    npi["1.frequency"]=1;npi["1.severity"]=1;npi["1.product"]=10;npi["1.distress"]=0;
    expect(validate("NPI",npi,SaveMode::Submit).value("1.product")==10,"manual product recalculated");
    npi["1.present"]=0;
    expect(validate("NPI",npi,SaveMode::Submit).value("1.product").isNull(),"absent symptom retains child");
    expect(validate("PSQI",{{"1","23:00"},{"3","06:00"}}).value("3")=="06:00","overnight sleep rejected");
    invalid("PSQI",{{"1","24:00"}},"1");
    for(const auto& code:{"../MOCAB","mocab","UNKNOWN"})
        expect(validateAssessmentAnswers(code,"1.0",{},SaveMode::Draft).code==ErrorCode::UnsupportedVersion,"unknown code accepted");
    expect(validateAssessmentAnswers("FAQ","2.0",{},SaveMode::Draft).code==ErrorCode::UnsupportedVersion,"unknown version accepted");
}
void useDatabase(const QString& directory) {
    if(QSqlDatabase::contains("adscale"))QSqlDatabase::database("adscale",false).close();
    qputenv("AD_SCALE_DATA_DIR",directory.toUtf8());expect(initializeDatabase(),"database init failed");
}
void roundtrip(const QTemporaryDir& directory) {
    useDatabase(directory.filePath("source"));expect(seedDemoHospitals(),"hospitals failed");
    RecordService records;PatientInput patient;patient.hospitalId="DEMO-H001";patient.name=QStringLiteral("多量表测试患者");
    const auto savedPatient=require(records.savePatient(patient));
    const QStringList codes={"MOCAB","SCD","SCDQ9","HAMD17","HAMA","EHI","MMSE","AVLTH","VFT","BNT","STT","GDS","FAQ","ECOG","NPI","PSQI","RBDSQ","ESS","CDR","ADASCOG","MES"};
    QMap<QString,Assessment> originals;
    for(const auto& code:codes) {
        AssessmentInput input;input.patientId=savedPatient.patientId;input.hospitalId="DEMO-H001";input.scaleCode=code;input.scaleVersion="1.0";
        auto draft=require(records.saveAssessment(input,SaveMode::Draft));
        expect(draft.status==AssessmentStatus::Draft,"draft status wrong");
        for(const auto& value:draft.answers)expect(value.isNull(),"empty draft changed into zero");
        input.assessmentId=draft.assessmentId;input.assessmentDate=QDate(2026,1,1);input.answers=validAnswers(code);
        // Exercise every optional paper field through the production writer.
        const auto base=read(":/storage/scales/"+code.toLower()+"-1.0.json").value("fields").toArray();
        for (const auto &item:entryFields(code,base)) {
            if (!item.toObject().value("supplemental").toBool()) continue;
            const auto field=item.toObject();
            const auto key=field["id"].toString();
            const auto kind=field["type"].toString();
            if (kind=="choice") input.answers[key]=field["options"].toArray().first();
            else if (kind=="multiChoice") input.answers[key]=QJsonArray{field["options"].toArray().first()};
            else if (kind=="number") input.answers[key]=field["minimum"].toDouble();
            else if (kind=="text") input.answers[key]=QJsonObject{{"raw","虚构原答"},{"reviewed",true}};
            else if (kind=="texts") input.answers[key]=QJsonObject{{"raw",QJsonArray{"猫","狗","猫"}},{"reviewed",true}};
            else throw std::runtime_error("unhandled test type");
        }
        if(code=="FAQ"||code=="ECOG")input.answers["1"]="NA";
        if(code=="ECOG"){input.answers["MEAN"]=2.5;input.answers["paper.ecog.item_sum"]=30;}
        if(code=="ESS") input.answers["S01"]=12;
        if(code=="AVLTH"){
            input.answers["N7"]=19;
            input.answers["paper.avlt.n7_left"]=10;
            input.answers["paper.avlt.n7_right"]=9;
        }
        if(code=="BNT") {
            input.answers["paper.bnt.cards[item_01].spontaneous"]=QJsonObject{{"raw","树"},{"reviewed",true}};
            input.answers["paper.bnt.cards[item_01].semantic_reply"]=QJsonObject{{"raw","未授权原答"},{"reviewed",false}};
        }
        if(code=="SCD") {
            input.answers["A9.1"]="2";
            input.answers["A9.2"]=QJsonArray{QStringLiteral("②"),QStringLiteral("①")};
            input.answers["B2"]="1";
            input.answers["B2.2"]=QJsonObject{{"systolic",140},{"diastolic",90}};
            input.answers["C2"]="1";
            input.answers["C2.1"]=QJsonObject{{"beer",0.5}};
        }
        if(code=="BNT") input.answers["S01"]=0;
        if(code=="EHI") {
            for (int i=1;i<=10;++i) input.answers[QString("F11.%1.R").arg(i)]=2;
        }
        if(code=="CDR"){input.answers["1"]=0.5;input.answers["SB"]=1.5;}
        if(code=="MES")input.answers["S01"]=100;
        if(code=="HAMA")input.answers["F10.2"]=QJsonObject{{"answer_state","refused"}};
        if(code=="STT")input.answers["A_SECONDS"]=120;
        if(code=="ADASCOG")input.answers["S01"]=75;
        if(code=="PSQI")input.answers["4"]=7.5;
        if(code=="ADASCOG")input.answers["7"]=3.33;
        auto filled=require(records.saveAssessment(input,SaveMode::Draft));
        expect(require(records.getAssessment(filled.assessmentId)).answers==filled.answers,"paper draft lost");
        const auto submitted=require(records.saveAssessment(input,SaveMode::Submit));
        expect(submitted.assessmentId==draft.assessmentId&&submitted.createdAt==draft.createdAt,"draft created a second record");
        originals.insert(submitted.assessmentId,submitted);
        auto invalidInput=input;invalidInput.answers["unknown-field"]=0;
        expect(records.saveAssessment(invalidInput,SaveMode::Submit).code==ErrorCode::ValidationError,"unknown field persisted");
        expect(require(records.getAssessment(submitted.assessmentId)).answers==submitted.answers,"failed update changed data");
    }
    auto db = QSqlDatabase::database("adscale");
    QSqlQuery query(db);
    auto checkValue=[&](QString code,QString field,QString expected) {
        query.prepare("SELECT value FROM scale_result JOIN scale_response USING(hospital_id,response_id) WHERE scale_code=? AND field_code=?");
        query.addBindValue(code);
        query.addBindValue(field);
        expect(query.exec() && query.next() && query.value(0).toString()==expected,"public value mismatch");
        query.finish();
    };
    checkValue("adas_cog","total_score","75");
    checkValue("psqi","q4","27000");
    checkValue("stt","a_test_elapsed","120");
    checkValue("avlt","n7_left","10");
    checkValue("avlt","n7_right","9");
    checkValue("ecog","item_sum","30");
    checkValue("bnt","cards[item_01].spontaneous",QString::fromUtf8("\"树\""));
    checkValue("bnt","cards[item_01].recognition","\"1\"");
    checkValue("vft","animals[seconds_01_15].words",QString::fromUtf8(R"(["猫","狗","猫"])"));
    expect(query.exec("SELECT count(*) FROM scale_result WHERE field_code='cards[item_01].semantic_reply'") && query.next() && query.value(0).toInt()==0,"unreviewed text leaked");
    query.finish();
    expect(query.exec("SELECT assessment FROM unified_history WHERE assessment IN (SELECT assessmentId FROM assessments WHERE scaleCode='MOCAB')") && query.next(),"missing history");
    const auto id = query.value(0).toString();
    query.finish();
    expect(db.transaction(),"transaction");
    expect(query.exec("UPDATE assessments SET answers=json_set(answers,'$.S01',20) WHERE scaleCode='MOCAB'"),"correction");
    expect(Unified::changeState(db,id,1,true).isEmpty(),"revision");
    expect(!Unified::changeState(db,id,1,true).isEmpty(),"stale correction");
    expect(query.exec("UPDATE assessments SET answers=json_remove(answers,'$.S01') WHERE scaleCode='MOCAB'"),"remove");
    expect(Unified::changeState(db,id,2,true).isEmpty(),"remove field");
    expect(query.exec("SELECT count(*) FROM scale_result JOIN scale_response USING(hospital_id,response_id) WHERE scale_code='mocab' AND field_code='total_score'") && query.next() && query.value(0).toInt()==0,"stale score");
    query.finish();
    expect(db.rollback(),"rollback");
    expect(db.transaction(),"begin void");
    expect(Unified::sync(db,id).isEmpty(),"retry");
    expect(Unified::changeState(db,id,1,false).isEmpty(),"void");
    expect(!Unified::changeState(db,id,1,true).isEmpty(),"stale restore");
    expect(Unified::changeState(db,id,2,true).isEmpty(),"restore");
    expect(db.commit(),"commit");
    expect(query.exec("CREATE TEMP TRIGGER reject_public BEFORE INSERT ON scale_result BEGIN SELECT RAISE(ABORT,'test'); END"),"trigger");
    AssessmentInput extra;
    extra.patientId=savedPatient.patientId;
    extra.hospitalId="DEMO-H001";
    extra.scaleCode="MOCAB";
    extra.scaleVersion="1.0";
    extra.assessmentDate=QDate(2026,1,1);
    extra.answers=validAnswers("MOCAB");
    expect(!records.saveAssessment(extra,SaveMode::Submit).ok(),"public failure ignored");
    expect(query.exec("DROP TRIGGER reject_public"),"drop test trigger");
    ReportService reports(records);
    expect(require(reports.summarize({})).assessmentCount==21,"mixed counts wrong");
    const auto file=directory.filePath("mixed.json");require(reports.exportData({},file));
    useDatabase(directory.filePath("target"));
    const auto imported=require(records.importData(file));
    expect(imported.hospitalCount==1&&imported.patientCount==1&&imported.assessmentCount==21,"mixed import counts wrong");
    const auto duplicate=require(records.importData(file));
    expect(duplicate.skippedObjectCount==23&&duplicate.assessmentCount==0,"mixed import not idempotent");
    QSqlDatabase::database("adscale",false).close();expect(initializeDatabase(),"reopen failed");
    for(const auto& record:require(records.findAssessments({}))) {
        const auto original=originals.value(record.assessmentId);
        expect(record.answers==original.answers&&record.scaleCode==original.scaleCode
            &&record.createdAt==original.createdAt&&record.updatedAt==original.updatedAt,"roundtrip/reopen changed data");
    }
    const auto single=directory.filePath("one.sqlite");
    auto current=QSqlDatabase::database("adscale");
    expect(Unified::exportDatabase(current,{id},single).isEmpty(),"filtered export");
    {
        auto reader=QSqlDatabase::addDatabase("QSQLITE","public-check");
        reader.setDatabaseName(single);
        reader.setConnectOptions("QSQLITE_OPEN_READONLY");
        expect(reader.open() && reader.tables().size()==2,"private tables leaked");
        QSqlQuery check(reader);
        expect(check.exec("SELECT count(*),min(scale_code) FROM scale_response") && check.next()
            && check.value(0).toInt()==1 && check.value(1).toString()=="mocab","export filter ignored");
        expect(check.exec("PRAGMA foreign_key_check") && !check.next(),"orphan data");
    }
    QSqlDatabase::removeDatabase("public-check");
    const auto target=qEnvironmentVariable("AD_AUDIT_COPY");
    const auto share=target.isEmpty()?directory.filePath("share.sqlite"):target+".sqlite";
    auto sourceDb=QSqlDatabase::database("adscale");
    const auto exported=Unified::exportDatabase(sourceDb,originals.keys(),share);
    if (!exported.isEmpty()) throw std::runtime_error(exported.toStdString());
    expect(!Unified::exportDatabase(sourceDb,originals.keys(),share).isEmpty(),"overwrite");
    expect(!Unified::exportDatabase(sourceDb,{"nothing"},directory.filePath("empty.db")).isEmpty(),"empty");
    const auto source=QSqlDatabase::database("adscale").databaseName();
    QSqlDatabase::database("adscale",false).close();
    if (!target.isEmpty()) expect(QFile::copy(source,target),"audit copy failed");
}
}
int main(int argc,char**argv) {
    QCoreApplication app(argc,argv);
    try {rules();QTemporaryDir temporary(QDir::current().filePath("multi-scale-XXXXXX"));expect(temporary.isValid(),"temp failed");roundtrip(temporary);
        qInfo()<<"PASS: 21 scales, typed fields, conditional children, NA, manual scores, save/export/import/reopen";return 0;
    }catch(const std::exception&e){if(QSqlDatabase::contains("adscale"))QSqlDatabase::database("adscale",false).close();qCritical()<<"FAIL:"<<e.what();return 1;}
}
