#include "shared/service_contract.h"
#include <QtWidgets>
#include "storage/assessmentvalidation.h"
#include <cmath>
using namespace AdScale;

namespace {
QJsonObject definition(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return {};
    return QJsonDocument::fromJson(file.readAll()).object();
}

void editForm(QWidget *owner, IRecordService &service, AssessmentInput input, bool readOnly)
{
    const auto form = definition(":/storage/scales/"+input.scaleCode.toLower()+"-1.0.json");
    QDialog dialog(owner);
    dialog.setWindowTitle(form["title"].toString());
    dialog.resize(850,660);
    auto layout = new QVBoxLayout(&dialog);
    auto date = new QDateEdit(input.assessmentDate.isValid()?input.assessmentDate:QDate::currentDate());
    date->setCalendarPopup(true);
    date->setDisplayFormat("yyyy-MM-dd");
    date->setEnabled(!readOnly);
    auto patient = service.getPatient(input.patientId);
    if (!patient.data) return;
    const auto &person = *patient.data;
    layout->addWidget(new QLabel(person.name+"    "+form["title"].toString()+"    评估日期"));
    layout->addWidget(date);
    if (input.assessmentId.isEmpty() && input.scaleCode=="SCD") {
        input.answers["P01"]=person.name;
        if (person.birthDate.isValid()) input.answers["A3"]=person.birthDate.toString(Qt::ISODate);
        if (person.sex!=Sex::Unknown) input.answers["A1"]=person.sex==Sex::Male?"1":"2";
    }
    auto scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    auto body = new QWidget;
    auto grid = new QFormLayout(body);
    grid->setRowWrapPolicy(QFormLayout::WrapLongRows);
    scroll->setWidget(body);
    layout->addWidget(scroll);
    auto progress = new QLabel;
    layout->addWidget(progress);
    QMap<QString,QWidget*> editors;
    QMap<QString,std::function<QJsonValue()>> readers;
    auto fields = form["fields"].toArray();
    if (input.scaleCode=="SCD") input.answers=normalizeResidents(input.answers);
    auto refresh = [&] {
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
            if (enabled) {
                ++total;
                if (!readers[id]().isNull()) ++filled;
            }
        }
        progress->setText(QString("已填写 %1 / %2 项").arg(filled).arg(total));
    };
    QString section;
    for (const auto &item:fields) {
        const auto f=item.toObject();
        const auto id=f["id"].toString(), type=f["type"].toString();
        auto value=input.answers.value(id);
        if (input.scaleCode=="SCD" && section!=id.left(1)) {
            section=id.left(1);
            grid->addRow(new QLabel("<b>"+section+" 组</b>"));
        }
        QWidget *editor=nullptr;
        if (f.contains("parts") && !value.isString()) {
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
            for (auto v:f["options"].toArray()) combo->addItem(v.toString(),v.toString());
            combo->setCurrentIndex(qMax(0,combo->findData(value.toString())));
            readers[id]=[combo] { return combo->currentIndex()>0?QJsonValue(combo->currentData().toString()):QJsonValue(); };
            QObject::connect(combo,&QComboBox::currentIndexChanged,&dialog,refresh);
            editor=combo;
        } else if (type=="multiChoice") {
            editor=new QWidget;
            auto row=new QHBoxLayout(editor);
            QList<QCheckBox*> boxes;
            QStringList labels={"配偶","子女","孙子女","父母","其他","不适用"};
            for (auto v:f["options"].toArray()) {
                auto box=new QCheckBox(labels.value(boxes.size(),v.toString()));
                box->setProperty("code",v.toString());
                box->setChecked(value.toArray().contains(v));
                row->addWidget(box);
                boxes.append(box);
            }
            for (auto box:boxes) QObject::connect(box,&QCheckBox::toggled,&dialog,[&,boxes,box](bool on){
                if (on) for (auto other:boxes)
                    if (box!=other && (box==boxes.last() || other==boxes.last())) other->setChecked(false);
                refresh();
            });
            readers[id]=[boxes] {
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
        auto label=new QLabel((f["required"].toBool()?"* ":"")+id+"  "+f["label"].toString());
        label->setWordWrap(true);
        label->setMaximumWidth(420);
        if (type=="choice" || (type=="number" && f.contains("sourceOptions"))) label->setText(label->text()+"\n"+f["sourceOptions"].toString());
        const bool group=input.scaleCode=="MOCAB" && (id.startsWith("4-") || id.startsWith("6-") || id.startsWith("9-"));
        if (!group && !f.contains("parts") && type!="multiChoice") {
            auto wrapper=new QWidget;
            auto row=new QHBoxLayout(wrapper);
            row->setContentsMargins(0,0,0,0);
            auto state=new QComboBox;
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
            grid->addRow(label,wrapper);
        } else grid->addRow(label,editor);
    }
    refresh();
    if (readOnly) body->setEnabled(false);
    auto actions=new QDialogButtonBox(QDialogButtonBox::Close);
    layout->addWidget(actions);
    QObject::connect(actions,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    if (!readOnly) for (auto mode:{SaveMode::Draft,SaveMode::Submit}) {
        if (input.expectedRevision>0 && mode==SaveMode::Draft) continue;
        auto button=actions->addButton(mode==SaveMode::Draft?"保存草稿":"正式提交",QDialogButtonBox::ActionRole);
        QObject::connect(button,&QPushButton::clicked,&dialog,[&,mode] {
            input.assessmentDate=date->date();
            for (auto it=editors.begin();it!=editors.end();++it)
                input.answers[it.key()]=it.value()->isEnabled()?readers[it.key()]():QJsonValue();
            auto result=service.saveAssessment(input,mode);
            if (result.ok()) { dialog.accept(); return; }
            QString message=result.message;
            if (!result.fieldErrors.isEmpty()) {
                const auto err=result.fieldErrors.first();
                message+="\n"+err.message;
                auto widget=editors.value(err.field.section('.',1));
                if (widget) { scroll->ensureWidgetVisible(widget); widget->setFocus(); }
            }
            QMessageBox::warning(&dialog,"保存失败",message);
        });
    }
    dialog.exec();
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
    scale->setCurrentIndex(scale->findData("SCD"));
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
    QObject::connect(static_cast<QTabWidget*>(parent),&QTabWidget::currentChanged,page,[=]{if(page->isVisible()) refresh();});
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
