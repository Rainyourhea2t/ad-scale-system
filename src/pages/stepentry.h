#pragma once
#include "guidedentry.h"

namespace StepEntry {
using Editors=QMap<QString,QWidget*>;
using Readers=QMap<QString,std::function<QJsonValue()>>;

inline bool respondent(const QString &code){
    return QStringList{"ESS","FAQ","EHI","GDS","PSQI","RBDSQ","SCDQ9","ECOG"}.contains(code);
}
inline QString caption(const QString &code){
    if(code=="FAQ")return "患者与家属填写";
    if(code=="ECOG")return "知情者填写";
    if(respondent(code))return "患者自填";
    if(code=="SCD")return "分段引导填写";
    if(code=="CDR" || code=="NPI")return "医生访谈填写";
    return "医生引导填写";
}

// Whitelist respondent fields. Leave clinician scoring, identities and free-text
// release decisions in the original editor.
inline bool included(QString code,QString id){
    if(code=="GDS")return id.startsWith("paper.gds15.q");
    if(code=="EHI")return id.endsWith(".L");
    if(code=="ECOG" || code=="FAQ" || code=="ESS")return id.toInt()>0;
    if(code=="SCDQ9" || code=="SCD")return id.startsWith("D0") && id.size()==3;
    if(code=="RBDSQ")return id=="paper.rbdsq.q6" || id.toDouble()>0;
    if(code=="PSQI")return id.toInt()>0 || (id.startsWith("paper.psqi.q") && !id.endsWith("description"));
    return false;
}

// Show the short number in the closed selector and the question in its list.
class QuestionList final : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    void initStyleOption(QStyleOptionViewItem *option,const QModelIndex &index)const override{
        QStyledItemDelegate::initStyleOption(option,index);
        option->text+="  "+index.data(Qt::UserRole).toString();
    }
};

class Steps final : public EntryPopup {
    const QString code;
    const bool self;
    const Editors &editors;
    const Readers &read;
    QFormLayout *form;
    QList<QJsonObject> items;
    QMap<QString,QJsonObject> rules;
    QComboBox *jump=new QComboBox,*sections=new QComboBox;
    QLabel *status=new QLabel,*title=new QLabel,*hint=new QLabel;
    QPushButton *back=new QPushButton("上一题"),*next=new QPushButton("下一题"),
        *clear=new QPushButton("清除本题");
    QVBoxLayout *inputs=new QVBoxLayout;
    QScrollArea *scroll=new QScrollArea;
    QString current;
    QStringList active;
    QWidget *borrowed=nullptr,*placeholder=nullptr;
    QList<QPushButton*> choices;
    QProgressBar *meter=new QProgressBar;
    QGridLayout *actions=new QGridLayout;
    QPushButton *done=new QPushButton;
    int columns=0;

    void resizeEvent(QResizeEvent *event) override{
        EntryPopup::resizeEvent(event);
        const int count=width()<475?2:4;
        if(columns==count)return;
        columns=count;
        int i=0;
        for(auto b:{back,clear,next,done}){
            actions->removeWidget(b);
            actions->addWidget(b,i/count,i%count);
            ++i;
        }
    }

    QString right(QString key)const{return key.chopped(1)+"R";}
    QString section(QString key)const{
        if(key.startsWith("paper."))return "纸表补录";
        static const QMap<QString,QString> names{
            {"P","登记信息"},{"A","基本资料"},{"B","既往史"},{"C","生活习惯"},
            {"D","记忆自评"},{"F","抑郁评估"},{"J","诊断记录"},{"K","随访计划"},
            {"S","签字"},{"W","联系方式"}};
        return key.left(1)+"  "+names.value(key.left(1),"其他");
    }
    bool answered(QString id)const{
        return !read[id]().isNull() && (!self || code!="EHI" || !read[right(id)]().isNull());
    }
    QString value(QString key)const{
        auto v=read[key]();
        if(code=="EHI" && self){
            auto r=read[right(key)]();
            if(v.isNull() && r.isNull())return {};
            return v.toVariant().toString()+"/"+r.toVariant().toString();
        }
        return v.toVariant().toString();
    }
    void setAnswer(const QString &answer){
        auto control=[&](QString key){
            auto w=editors[key];
            return w->objectName()==key?w:w->findChild<QWidget*>(key);
        };
        if(auto combo=qobject_cast<QComboBox*>(control(current))){
            combo->setCurrentIndex(answer.isEmpty()?0:combo->findData(answer));
        }else if(auto line=qobject_cast<QLineEdit*>(control(current))){
            if(code=="EHI"){
                auto other=qobject_cast<QLineEdit*>(control(right(current)));
                if(!other)return;
                line->setText(answer.section('/',0,0));
                other->setText(answer.section('/',1,1));
            }else line->setText(answer);
        }
        updateProgress();
    }
    // The clinician edits the actual form control. Restore its exact layout
    // position before navigation and before destroying this dialog.
    void release(){
        if(borrowed){
            inputs->removeWidget(borrowed);
            borrowed->setParent(form->parentWidget());
            delete form->replaceWidget(placeholder,borrowed);
            delete placeholder;
            borrowed->show();
            borrowed=nullptr;
        }
        while(auto item=inputs->takeAt(0)){
            item->widget()->hide();
            item->widget()->deleteLater();
            delete item;
        }
        choices.clear();
    }
    void select(QString id){
        if(id.isEmpty())return;
        release();
        current=id;
        auto f=items.at(activeIndex(id));
        auto rule=rules.value(id);
        QString text=f["label"].toString();
        if(self && !rule["prompt"].toString().isEmpty())text=rule["prompt"].toString();
        if(code=="ESS")text=text.section(" / ",-1);
        title->setText(text);
        hint->setText(self?instructions():f["sourceOptions"].toString());
        hint->setVisible(!hint->text().isEmpty());
        if(!self){
            borrowed=editors[id];
            placeholder=new QWidget;
            delete form->replaceWidget(borrowed,placeholder);
            inputs->addWidget(borrowed);
            borrowed->show();
        }else if(rule["options"].toArray().isEmpty()){
            auto source=editors[id]->findChild<QLineEdit*>(id);
            if(!source)source=qobject_cast<QLineEdit*>(editors[id]);
            if(source){
                auto line=new QLineEdit(source->text());
                line->setPlaceholderText(source->placeholderText());
                line->setAccessibleName(text);
                inputs->addWidget(line);
                connect(line,&QLineEdit::textChanged,source,&QLineEdit::setText);
                connect(source,&QLineEdit::textChanged,line,&QLineEdit::setText);
            }
        }else{
            for(auto option:rule["options"].toArray()){
                const auto pair=option.toArray();
                auto label=pair[1].toString();
                if(code=="EHI")label=label.section("（",0,0);
                auto b=new QPushButton;
                b->setObjectName("answer-"+pair[0].toString());
                b->setAccessibleName(label);
                auto caption=new QLabel(label);
                caption->setTextFormat(Qt::PlainText);
                caption->setWordWrap(true);
                caption->setAlignment(Qt::AlignCenter);
                caption->setAttribute(Qt::WA_TransparentForMouseEvents);
                auto paintLabel=[caption](bool checked){
                    caption->setStyleSheet(checked?"background:transparent;color:#ffffff":"background:transparent;color:#173752");
                };
                paintLabel(false);
                connect(b,&QPushButton::toggled,caption,paintLabel);
                auto row=new QVBoxLayout(b);
                row->setContentsMargins(5,5,5,5);
                row->addWidget(caption);
                b->setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Minimum);
                b->setAutoDefault(false);
                b->setCheckable(true);
                b->setProperty("answer",pair[0].toString());
                inputs->addWidget(b);
                b->show();
                choices<<b;
                connect(b,&QPushButton::clicked,this,[this,b]{setAnswer(b->property("answer").toString());});
            }
        }
        updateProgress();
        scroll->verticalScrollBar()->setValue(0);
    }
    int activeIndex(QString id)const{
        for(int i=0;i<items.size();++i)if(items[i]["id"]==id)return i;
        return -1;
    }
    QString instructions()const{
        if(code=="FAQ")return "请患者和知情者共同评价这项活动的完成情况。";
        if(code=="ESS")return "在这个情境下，您打瞌睡或睡着的可能性有多大？";
        if(code=="EHI")return "做这个动作时，您通常使用哪只手？";
        if(code=="GDS")return "请选择过去一周内最适合您的答案。";
        if(code=="PSQI")return current=="1" || current=="3"
            ?"请根据过去一个月的情况，用 24 小时制填写时间，例如 22:30。":"请根据过去一个月的睡眠情况回答。";
        if(code=="ECOG")return "请知情者将患者现在的表现与 10 年前比较。";
        return "请选择符合您情况的答案。";
    }
public:
    Steps(QWidget *owner,QString scale,bool patient,bool demoMode,const QJsonArray &fields,
          const Editors &controls,const Readers &answers,QFormLayout *grid)
        :EntryPopup(owner,!patient || demoMode),code(scale),self(patient),editors(controls),read(answers),form(grid){
        setWindowTitle(code+" · "+(patient && code=="SCD"?QString("患者自填 D 组"):caption(code)));
        if(self){
            QFile file(":/storage/unified/rules.json");
            if(file.open(QIODevice::ReadOnly)){
                auto dict=QJsonDocument::fromJson(file.readAll()).object();
                for(auto row:dict[code=="SCD"?"SCDQ9":code].toArray()){
                    auto r=row.toObject();
                    rules.insert(r["key"].toString(),r);
                }
            }
        }
        for(auto v:fields){
            auto f=v.toObject();
            auto key=f["id"].toString();
            if(!self || included(code,key))items<<f;
        }
        auto outer=new QVBoxLayout(this);
        outer->setContentsMargins(14,10,14,12);
        outer->setSpacing(8);
        scroll->setWidgetResizable(true);
        scroll->setFrameShape(QFrame::NoFrame);
        auto content=new QWidget;
        scroll->setWidget(content);
        setStyleSheet("QWidget{background:white;color:#173752;font-size:16px}"
            "QLineEdit,QComboBox,QPushButton{min-height:38px;border:1px solid #b7cbd6;border-radius:6px;padding:0 9px}"
            "QPushButton:hover,QPushButton:focus{background:#eef8f7;border-color:#08777e}"
            "QPushButton:checked,QPushButton#return{background:#086b68;color:white}"
            "QLineEdit{padding:0 3px}"
            "QProgressBar{background:#e3eef0;border:0} QProgressBar::chunk{background:#08777e}"
            "QWidget:disabled{color:#82949b}");
        auto box=new QVBoxLayout(content);
        box->setContentsMargins(2,6,2,6);
        box->setSpacing(7);
        status->setStyleSheet("color:#096c69;font-weight:bold");
        title->setStyleSheet("font-size:20px;font-weight:bold");
        for(auto l:{status,title,hint}){l->setWordWrap(true);l->setTextFormat(Qt::PlainText);}
        jump->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        jump->setObjectName("stepJump");jump->setAccessibleName("跳转题目");
        jump->setItemDelegate(new QuestionList(jump));
        auto header=new QHBoxLayout;
        header->addWidget(status,1);
        header->addWidget(jump);
        jump->setMinimumWidth(120);
        outer->addLayout(header);
        meter->setFixedHeight(5);
        meter->setTextVisible(false);
        outer->addWidget(meter);
        outer->addWidget(scroll,1);
        box->addWidget(sections);
        sections->setVisible(code=="SCD" && !self);
        sections->setAccessibleName("跳转分组");
        connect(sections,&QComboBox::activated,this,[this](int row){
            select(sections->itemData(row).toString());
        });
        box->addWidget(title);
        box->addWidget(hint);
        box->addLayout(inputs);
        box->addStretch();
        done->setText(self?"交回评估员":"返回量表");
        done->setObjectName("return");
        for(auto b:{back,clear,next,done})b->setAutoDefault(false);
        outer->addLayout(actions);
        connect(jump,&QComboBox::activated,this,[this](int i){select(active.value(i));});
        connect(back,&QPushButton::clicked,this,[this]{select(active.value(active.indexOf(current)-1));});
        connect(next,&QPushButton::clicked,this,[this]{select(active.value(active.indexOf(current)+1));});
        connect(done,&QPushButton::clicked,this,[this]{reject();});
        connect(clear,&QPushButton::clicked,this,[this]{
            if(self)setAnswer({});
            else{
                auto all=borrowed->findChildren<QWidget*>();
                all.prepend(borrowed);
                for(auto w:all){
                    if(auto c=qobject_cast<QComboBox*>(w))c->setCurrentIndex(0);
                    if(auto b=qobject_cast<QCheckBox*>(w))b->setChecked(false);
                    if(auto l=qobject_cast<QLineEdit*>(w))l->clear();
                }
            }
        });
        int height=self?((code=="ECOG" || code=="FAQ")?500:(code=="PSQI" || code=="ESS")?450:385):(code=="SCD"?365:300);
        resize(QSize(640,height).boundedTo(owner->screen()->availableGeometry().size()-QSize(48,90)));
    }
    ~Steps() override {release();}
    bool start(){
        updateProgress();
        if(active.isEmpty())return false;
        QString start=active.first();
        for(auto id:active)if(!answered(id)){start=id;break;}
        select(start);
        return true;
    }
    void updateProgress(){
        QStringList keys;
        int answered=0;
        for(const auto &item:items){
            auto key=item["id"].toString();
            if(!editors[key]->isEnabled())continue;
            if(self && (read[key]().isObject() || (code=="EHI" && read[right(key)]().isObject())))continue;
            keys<<key;
            if(this->answered(key))++answered;
        }
        if(active!=keys){
            active=keys;
            jump->clear();
            sections->clear();
            for(const auto &item:items){
                auto key=item["id"].toString();
                if(!active.contains(key))continue;
                if(code=="SCD" && !self && sections->findText(section(key))<0)
                    sections->addItem(section(key),key);
                auto label=item["label"].toString();
                if(self && !rules.value(key)["prompt"].toString().isEmpty())
                    label=rules.value(key)["prompt"].toString();
                if(code=="ESS")label=label.section(" / ",-1);
                jump->addItem(self?QString("第 %1 题").arg(jump->count()+1):key,label);
            }
        }
        int i=active.indexOf(current);
        if(i<0)return;
        jump->setCurrentIndex(i);
        if(code=="SCD" && !self)sections->setCurrentText(section(current));
        status->setText(QString("已答 %1 / %2").arg(answered).arg(active.size()));
        meter->setRange(0,active.size());
        meter->setValue(answered);
        back->setEnabled(i>0);
        next->setEnabled(i+1<active.size());
        clear->setEnabled((self && code=="EHI")?!value(current).isEmpty():!read[current]().isNull());
        for(auto b:choices)b->setChecked(b->property("answer").toString()==value(current));
    }
};
}
