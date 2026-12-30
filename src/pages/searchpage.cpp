#include "storage/access.h"
#include "storage/recordservice.h"
#include <QPlainTextEdit>
#include <QScreen>
#include "searchpage.h"
#include <QCheckBox>
#include <QComboBox>
#include <QCompleter>
#include <QDateEdit>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QGridLayout>
#include <QHeaderView>
#include <QJsonDocument>
#include <QLabel>
#include <QPushButton>
#include <QSignalBlocker>
#include <QTableWidget>
#include <QTextEdit>
#include <QVBoxLayout>

#include <QSqlQuery>
#include <QSqlDatabase>
#include <QSet>
#include <QJsonArray>
#include <QSaveFile>
#include "storage/unified/writer.h"
#include "storage/workflow.h"
using namespace AdScale;

static QJsonArray publicResults(const QList<Assessment> &records,int &details)
{
    QJsonArray forms;
    QSqlQuery query(QSqlDatabase::database("adscale",false));
    if (!query.prepare("SELECT r.hospital_id,r.response_id,r.patient_id,r.scale_code,r.assessment_date,r.revision,"
                       "d.field_code,d.occurrence_key,d.purpose,d.value_type,d.value,d.answer_state,d.option_code "
                       "FROM assessment_response_map m JOIN unified_history h ON h.assessment=m.assessment "
                       "JOIN scale_response r ON r.hospital_id=h.hospital AND r.response_id=m.response "
                       "JOIN scale_result d USING(hospital_id,response_id) WHERE m.assessment=? AND m.live=1 "
                       "ORDER BY r.response_id,d.field_code,d.occurrence_key")) { details=-1; return {}; }
    for (const auto &record:records) {
        if (record.status!=AssessmentStatus::Submitted) continue;
        query.bindValue(0,record.assessmentId);
        if (!query.exec()) { details=-1; return {}; }
        QJsonObject form;
        QJsonArray results;
        while (query.next()) {
            if (form["response_id"].toString()!=query.value(1).toString()) {
                if (!results.isEmpty()) { form["results"]=results; forms.append(form); }
                results=QJsonArray();
                for (auto key:{"hospital_id","response_id","patient_id","scale_code","assessment_date","revision"})
                    form[key]=QJsonValue::fromVariant(query.value(key));
            }
            QJsonObject row;
            for (auto key:{"field_code","occurrence_key","purpose","value_type","answer_state","option_code"})
                row[key]=query.isNull(key)?QJsonValue():QJsonValue::fromVariant(query.value(key));
            row["value"]=query.isNull(10)?QJsonValue():QJsonDocument::fromJson("["+query.value(10).toByteArray()+"]").array().at(0);
            results.append(row);
            ++details;
        }
        if (!results.isEmpty()) { form["results"]=results; forms.append(form); }
    }
    return forms;
}

namespace {

QString statusName(AssessmentStatus status)
{
    return status == AssessmentStatus::Draft
        ? QStringLiteral("草稿") : QStringLiteral("已提交");
}

QComboBox* filterBox(QWidget* parent)
{
    auto* box = new QComboBox(parent);
    box->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    box->setMinimumContentsLength(10);
    box->addItem(QStringLiteral("不限"), QString());
    return box;
}

void fillChoices(QComboBox* box, const QMap<QString, QString>& choices)
{
    const QSignalBlocker block(box);
    const QString previous = box->currentData().toString();
    box->clear();
    box->addItem(QStringLiteral("不限"), QString());
    for (auto it = choices.cbegin(); it != choices.cend(); ++it) {
        box->addItem(it.value(), it.key());
    }
    const int index = box->findData(previous);
    box->setCurrentIndex(qMax(index, 0));
}

QLabel* plainLabel(QWidget* parent)
{
    auto* label = new QLabel(parent);
    label->setTextFormat(Qt::PlainText);
    label->setWordWrap(true);
    return label;
}

} // namespace

SearchPage::SearchPage(QWidget* parent, IRecordService* records,
    IReportService* reports, bool demo)
    : QWidget(parent), records_(records), reports_(reports)
{
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(32, 28, 32, 18);
    layout->setSpacing(12);

    auto* titleRow = new QHBoxLayout;
    auto* heading = new QLabel(QStringLiteral("查询与统计"), this);
    heading->setObjectName("heading");
    QFont titleFont = heading->font();
    titleFont.setPointSize(18);
    titleFont.setBold(true);
    heading->setFont(titleFont);
    titleRow->addWidget(heading, 1);
    importButton_ = new QPushButton(QStringLiteral("导入数据…"), this);
    exportJsonButton_ = new QPushButton(QStringLiteral("导出 JSON…"), this);
    exportExcelButton_ = new QPushButton(QStringLiteral("导出 Excel…"), this);
    titleRow->addWidget(importButton_);
    titleRow->addWidget(exportJsonButton_);
    titleRow->addWidget(exportExcelButton_);
    if (!demo) {
        auto button=new QPushButton("导出脱敏结果…",this);
        button->setObjectName("publicExport");
        titleRow->addWidget(button);
        connect(button,&QPushButton::clicked,this,[this] {
            if (!appliedFilter_) { showMessage("请先查询"); return; }
            auto records=records_->findAssessments(*appliedFilter_);
            if (!records.data) { showMessage(records.message); return; }
            QString selected="统一结果库 v1.0.0 (*.sqlite)";
            auto path=QFileDialog::getSaveFileName(this,"导出公共结果","public-v1.0.0",
                "统一结果库 v1.0.0 (*.sqlite);;JSON (*.json)",&selected);
            if (path.isEmpty()) return;
            if(!Access::admin() || !Access::logFile(path,"申请公共库导出")){showMessage("需要管理员权限");return;}
            if (selected.contains("*.sqlite")) {
                if (!path.endsWith(".sqlite",Qt::CaseInsensitive)) path+=".sqlite";
                QStringList ids;
                for (const auto &record:*records.data)
                    if (record.status==AssessmentStatus::Submitted) ids.append(record.assessmentId);
                QSet<QString> covered;
                QSqlQuery check(QSqlDatabase::database("adscale",false));
                if (!check.exec("SELECT DISTINCT assessment FROM assessment_response_map WHERE live=1")) {
                    showMessage("核对公共答卷失败");
                    return;
                }
                while (check.next()) covered.insert(check.value(0).toString());
                int skipped=0;
                for (const auto &id:ids) if (!covered.contains(id)) ++skipped;
                auto error=Unified::exportDatabase(QSqlDatabase::database("adscale",false),ids,path);
                if(error.isEmpty() && !Access::logFile(path,"完成公共库导出"))error="文件已写入，审计记录失败";
                showMessage(error.isEmpty()?QString("已导出统一结果库 v1.0.0，%1 次评估有公共结果，%2 次无有效公共答卷。")
                    .arg(ids.size()-skipped).arg(skipped):error);
                return;
            }
            int count=0;
            auto forms=publicResults(*records.data,count);
            if (count<0) { showMessage("公共查询失败"); return; }
            if (!path.endsWith(".json",Qt::CaseInsensitive)) path+=".json";
            QSaveFile file(path);
            auto data=QJsonDocument(QJsonObject{{"version","1.0.0"},{"responses",forms}}).toJson();
            if (!file.open(QIODevice::WriteOnly) || file.write(data)!=data.size() || !file.commit())
                showMessage("导出失败");
            else showMessage(QString("已导出 %1 份公共答卷").arg(forms.size()));
        });
    }
    layout->addLayout(titleRow);

    if (demo) {
        auto* notice = plainLabel(this);
        notice->setText(QStringLiteral("演示模式 · 当前显示虚构数据，可查询和导出。"));
        layout->addWidget(notice);
    }

    auto* filters = new QGridLayout;
    filters->setHorizontalSpacing(10);
    filters->setVerticalSpacing(8);
    filters->setColumnStretch(1, 1);
    filters->setColumnStretch(3, 1);
    layout->addLayout(filters);

    patient_ = filterBox(this);
    patient_->setEditable(true);
    patient_->setInsertPolicy(QComboBox::NoInsert);
    patient_->completer()->setFilterMode(Qt::MatchContains);
    patient_->completer()->setCaseSensitivity(Qt::CaseInsensitive);
    patient_->setToolTip(QStringLiteral("输入姓名或院内编号，再选择匹配的患者。"));
    hospital_ = filterBox(this);
    scale_ = filterBox(this);
    state_ = filterBox(this);
    state_->addItem(QStringLiteral("草稿"), static_cast<int>(AssessmentStatus::Draft));
    state_->addItem(QStringLiteral("已提交"), static_cast<int>(AssessmentStatus::Submitted));

    const auto addChoice = [this, filters](int row, int column,
                               const QString& name, QComboBox* box) {
        auto* label = new QLabel(name, this);
        label->setBuddy(box);
        box->setAccessibleName(name);
        filters->addWidget(label, row, column);
        filters->addWidget(box, row, column + 1);
    };
    addChoice(0, 0, QStringLiteral("患者"), patient_);
    addChoice(0, 2, QStringLiteral("评估医院"), hospital_);
    addChoice(1, 0, QStringLiteral("量表"), scale_);
    addChoice(1, 2, QStringLiteral("状态"), state_);

    const auto addDate = [this, filters](int column, const QString& name,
                             QCheckBox*& enabled, QDateEdit*& input) {
        enabled = new QCheckBox(name, this);
        input = new QDateEdit(QDate::currentDate(), this);
        input->setDisplayFormat(QStringLiteral("yyyy-MM-dd"));
        input->setCalendarPopup(true);
        input->setAccessibleName(name);
        input->setEnabled(false);
        filters->addWidget(enabled, 2, column);
        filters->addWidget(input, 2, column + 1);
        connect(enabled, &QCheckBox::toggled, input, &QWidget::setEnabled);
    };
    addDate(0, QStringLiteral("起始日期"), useFrom_, dateFrom_);
    addDate(2, QStringLiteral("结束日期"), useTo_, dateTo_);
    searchButton_ = new QPushButton(QStringLiteral("查询"), this);
    searchButton_->setObjectName("primary");
    searchButton_->setMinimumWidth(84);
    auto reset=new QPushButton("重置",this);
    reset->setToolTip("清除全部筛选条件，点击查询后更新结果");
    auto controls=new QHBoxLayout;
    controls->setSpacing(8);
    controls->addWidget(reset);
    controls->addWidget(searchButton_);
    filters->addLayout(controls,2,4);
    connect(reset,&QPushButton::clicked,this,[this]{
        const QSignalBlocker patientBlock(patient_), hospitalBlock(hospital_), scaleBlock(scale_), stateBlock(state_);
        for(auto box:{patient_,hospital_,scale_,state_})box->setCurrentIndex(0);
        patient_->setEditText(patient_->itemText(0));
        useFrom_->setChecked(false);useTo_->setChecked(false);
        dateFrom_->setDate(QDate::currentDate());dateTo_->setDate(QDate::currentDate());
        filtersChanged();
    });

    statistics_ = plainLabel(this);
    statistics_->setTextFormat(Qt::RichText);
    statistics_->setObjectName("resultSummary");
    auto summaryLine=new QHBoxLayout;
    summaryLine->addWidget(statistics_,1);
    toggleCounts_=new QPushButton(this);
    toggleCounts_->setObjectName("link");
    toggleCounts_->setCheckable(true);
    toggleCounts_->hide();
    summaryLine->addWidget(toggleCounts_);
    layout->addLayout(summaryLine);
    scaleCounts_ = plainLabel(this);
    scaleCounts_->setObjectName("hint");
    scaleCounts_->hide();
    connect(toggleCounts_,&QPushButton::toggled,this,[this](bool expanded){
        scaleCounts_->setVisible(expanded);
        toggleCounts_->setText(expanded?"收起分项":toggleCounts_->property("caption").toString());
    });
    layout->addWidget(scaleCounts_);

    table_ = new QTableWidget(0, 6, this);
    table_->setAccessibleName(QStringLiteral("评估记录列表"));
    table_->setHorizontalHeaderLabels({QStringLiteral("评估日期"), QStringLiteral("患者"),
        QStringLiteral("评估医院"), QStringLiteral("量表"), QStringLiteral("版本"),
        QStringLiteral("状态")});
    table_->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    for (int column : {0, 4, 5}) {
        table_->horizontalHeader()->setSectionResizeMode(column, QHeaderView::ResizeToContents);
    }
    table_->verticalHeader()->hide();
    table_->verticalHeader()->setDefaultSectionSize(44);
    placeholder_=plainLabel(table_->viewport());
    placeholder_->setObjectName("queryPlaceholder");
    placeholder_->setAlignment(Qt::AlignCenter);
    placeholder_->setAttribute(Qt::WA_TransparentForMouseEvents);
    auto emptyLayout=new QVBoxLayout(table_->viewport());
    emptyLayout->addWidget(placeholder_);
    placeholder_->hide();
    table_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table_->setSelectionBehavior(QAbstractItemView::SelectRows);
    table_->setSelectionMode(QAbstractItemView::SingleSelection);
    table_->setShowGrid(false);
    table_->setWordWrap(false);
    layout->addWidget(table_, 1);

    auto* footer = new QHBoxLayout;
    message_ = plainLabel(this);
    footer->addWidget(message_, 1);
    detailButton_ = new QPushButton(QStringLiteral("查看详情…"), this);
    footer->addWidget(detailButton_);
    layout->addLayout(footer);

    for (auto* box : {patient_, hospital_, scale_, state_}) {
        connect(box, &QComboBox::currentTextChanged, this, &SearchPage::filtersChanged);
        connect(box, &QComboBox::currentIndexChanged, this, &SearchPage::filtersChanged);
    }
    for (auto* check : {useFrom_, useTo_}) {
        connect(check, &QCheckBox::toggled, this, &SearchPage::filtersChanged);
    }
    for (auto* date : {dateFrom_, dateTo_}) {
        connect(date, &QDateEdit::dateChanged, this, &SearchPage::filtersChanged);
    }
    connect(searchButton_, &QPushButton::clicked, this, [this] { search(); });
    connect(importButton_, &QPushButton::clicked, this, &SearchPage::importData);
    connect(exportJsonButton_, &QPushButton::clicked, this,
        [this] { exportData(ExportFormat::Json); });
    connect(exportExcelButton_, &QPushButton::clicked, this,
        [this] { exportData(ExportFormat::Excel); });
    connect(detailButton_, &QPushButton::clicked, this, &SearchPage::showDetails);
    connect(table_, &QTableWidget::cellDoubleClicked, this, &SearchPage::showDetails);
    connect(table_, &QTableWidget::itemSelectionChanged, this, [this] {
        detailButton_->setEnabled(table_->currentRow() >= 0 && !table_->selectedItems().isEmpty());
    });

    const bool ready = records_ && reports_;
    for (auto* box : {patient_, hospital_, scale_, state_}) {
        box->setEnabled(ready);
    }
    useFrom_->setEnabled(ready);
    useTo_->setEnabled(ready);
    searchButton_->setEnabled(ready);
    reset->setEnabled(ready);
    importButton_->setVisible(!demo);
    importButton_->setEnabled(ready && !demo);
    setExportEnabled(false);
    detailButton_->setEnabled(false);
    if (!ready) {
        showMessage(QStringLiteral("等待接入数据服务。"));
    }
}

void SearchPage::selectPatient(const QString &id)
{
    const int index=id.isEmpty()?0:patient_->findData(id);
    if(index<0){
        patient_->setCurrentIndex(-1);
        clearResults();
        showMessage(QStringLiteral("患者不在当前列表中，请重新选择患者后查询。"));
        return;
    }
    patient_->setCurrentIndex(index);
    search();
}

bool SearchPage::refresh()
{
    if (!records_ || !reports_) {
        return false;
    }
    const auto hospitals = records_->listHospitals();
    const auto patients = records_->findPatients({});
    const auto assessments = records_->findAssessments({});
    if (!hospitals.ok() || !patients.ok() || !assessments.ok()) {
        clearResults();
        if (!hospitals.ok()) {
            showMessage(hospitals.message);
        } else if (!patients.ok()) {
            showMessage(patients.message);
        } else {
            showMessage(assessments.message);
        }
        return false;
    }

    hospitalNames_.clear();
    for (const auto& hospital : *hospitals.data) {
        hospitalNames_.insert(hospital.hospitalId, hospital.name);
    }

    patientNames_.clear();
    QMap<QString, QString> patientChoices;
    for (const auto& patient : *patients.data) {
        patientNames_.insert(patient.patientId, patient.name);
        QString label = QStringLiteral("%1 · %2").arg(patient.name,
            hospitalNames_.value(patient.hospitalId, patient.hospitalId));
        const QString identifier = patient.localPatientNo.isEmpty()
            ? patient.patientId : patient.localPatientNo;
        patientChoices.insert(patient.patientId, label + QStringLiteral(" · ") + identifier);
    }

    QMap<QString, QString> scales;
    for (const auto& assessment : *assessments.data) {
            scales.insert(assessment.scaleCode,
            assessment.scaleCode+"   "+ScaleCatalog::resolve(assessment.scaleCode)["title"].toString());
    }
    fillChoices(patient_, patientChoices);
    fillChoices(hospital_, hospitalNames_);
    fillChoices(scale_, scales);
    return search();
}

bool SearchPage::search()
{
    appliedFilter_.reset();
    setExportEnabled(false);

    AssessmentFilter filter;
    const QString patientText = patient_->currentText();
    if (patientText.trimmed().isEmpty()) {
        const QSignalBlocker block(patient_);
        patient_->setCurrentIndex(0);
        patient_->setEditText(patient_->itemText(0));
    } else if (patientText != patient_->itemText(0)) {
        const int selected = patient_->currentIndex();
        if (selected <= 0 || patientText != patient_->itemText(selected)) {
            clearResults();
            showMessage(QStringLiteral("请从患者下拉列表选择匹配的患者。"));
            return false;
        }
        filter.patientId = patient_->currentData().toString();
    }
    filter.hospitalId = hospital_->currentData().toString();
    filter.scaleCode = scale_->currentData().toString();
    if (state_->currentIndex() > 0) {
        filter.status = static_cast<AssessmentStatus>(state_->currentData().toInt());
    }
    if (useFrom_->isChecked()) {
        filter.dateFrom = dateFrom_->date();
    }
    if (useTo_->isChecked()) {
        filter.dateTo = dateTo_->date();
    }
    if (filter.dateFrom.isValid() && filter.dateTo.isValid()
        && filter.dateFrom > filter.dateTo) {
        clearResults();
        showMessage(QStringLiteral("起始日期应早于或等于结束日期。"));
        return false;
    }

    const auto records = records_->findAssessments(filter);
    if (!records.ok()) {
        clearResults();
        showMessage(records.message);
        return false;
    }
    const auto statistics = reports_->summarize(filter);
    if (!statistics.ok()) {
        clearResults();
        showMessage(statistics.message);
        return false;
    }
    showResults(*records.data, *statistics.data);
    showMessage(records.data->isEmpty()
        ? QStringLiteral("没有符合条件的评估记录。可调整筛选条件后再查询。") : QString());
    appliedFilter_ = filter;
    setExportEnabled(!records.data->isEmpty());
    return true;
}

void SearchPage::filtersChanged()
{
    clearResults();
    showMessage(QStringLiteral("筛选条件已更改，点击“查询”更新结果。"));
}

void SearchPage::clearResults()
{
    appliedFilter_.reset();
    setExportEnabled(false);
    table_->setRowCount(0);
    detailButton_->setEnabled(false);
    statistics_->clear();
    statistics_->hide();
    toggleCounts_->setChecked(false);
    toggleCounts_->hide();
    scaleCounts_->hide();
}

void SearchPage::showResults(const QList<Assessment>& records, const Statistics& statistics)
{
    auto metric=[](QString title,qsizetype count,QString unit){
        return QString("%1 &nbsp;<b style='color:#075f59;font-size:18px'>%2</b>&nbsp;%3")
            .arg(title).arg(count).arg(unit);
    };
    QStringList summary{metric("患者",statistics.patientCount,"位"),metric("记录",statistics.assessmentCount,"份"),
                        metric("草稿",statistics.draftCount,"份"),metric("已提交",statistics.submittedCount,"份")};

    if (QSqlDatabase::contains("adscale") && QSqlDatabase::database("adscale",false).isOpen()) {
        int count=0;
        auto forms=publicResults(records,count);
        if (count>=0)summary<<metric("公共答卷",forms.size(),"份")<<metric("明细",count,"条");
    }
    statistics_->setText(summary.join("　 "));
    statistics_->setVisible(!records.isEmpty());
    QStringList byScale;
    for (auto it = statistics.countByScale.cbegin(); it != statistics.countByScale.cend(); ++it) {
        byScale.append(QStringLiteral("%1 %2 份")
        .arg(ScaleCatalog::resolve(it.key())["title"].toString()).arg(it.value()));
    }
    scaleCounts_->setText(byScale.join(QStringLiteral("　")));
    const bool fold=byScale.size()>3;
    toggleCounts_->setChecked(false);
    toggleCounts_->setProperty("caption",QString("按量表查看 (%1)").arg(byScale.size()));
    toggleCounts_->setText(toggleCounts_->property("caption").toString());
    toggleCounts_->setVisible(fold);
    scaleCounts_->setVisible(!fold && !byScale.isEmpty());

    table_->setRowCount(0);
    table_->setRowCount(records.size());
    detailButton_->setEnabled(false);
    for (int row = 0; row < records.size(); ++row) {
        const auto& record = records.at(row);
        const QStringList values{
            record.assessmentDate.isValid() ? record.assessmentDate.toString(Qt::ISODate)
                                            : QStringLiteral("未填写"),
            patientNames_.value(record.patientId, record.patientId),
            hospitalNames_.value(record.hospitalId, record.hospitalId),
            ScaleCatalog::resolve(record.scaleCode)["title"].toString(), record.scaleVersion, statusName(record.status)
        };
        for (int column = 0; column < values.size(); ++column) {
            auto* item = new QTableWidgetItem(values.at(column));
            item->setToolTip(values.at(column).toHtmlEscaped());
            table_->setItem(row, column, item);
        }
        table_->item(row, 0)->setData(Qt::UserRole, record.assessmentId);
    }
}

void SearchPage::showDetails()
{
    const auto* item = table_->item(table_->currentRow(), 0);
    if (!item) {
        return;
    }
    const auto result = records_->getAssessment(item->data(Qt::UserRole).toString());
    if (!result.ok()) {
        showMessage(result.message);
        return;
    }
    const auto& record = *result.data;
    QDialog dialog(this);
    dialog.setWindowTitle(QStringLiteral("评估记录详情"));
    dialog.resize(580, 420);
    auto* layout = new QVBoxLayout(&dialog);

    auto* heading = plainLabel(&dialog);
    heading->setText(QStringLiteral("%1 · %2　%3").arg(
        patientNames_.value(record.patientId, record.patientId),
        ScaleCatalog::resolve(record.scaleCode)["title"].toString(), statusName(record.status)));
    layout->addWidget(heading);
    auto* metadata = plainLabel(&dialog);
    const QString date = record.assessmentDate.isValid()
        ? record.assessmentDate.toString(Qt::ISODate) : QStringLiteral("日期未填写");
    metadata->setText(QStringLiteral("%1 · %2 · 量表版本 %3").arg(
        hospitalNames_.value(record.hospitalId, record.hospitalId), date, record.scaleVersion));
    layout->addWidget(metadata);

    auto* answers = new QTextEdit(&dialog);
    answers->setAccessibleName(QStringLiteral("题号与答案"));
    answers->setReadOnly(true);
    answers->setPlainText(QString::fromUtf8(QJsonDocument(record.answers).toJson()));
    layout->addWidget(answers, 1);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Close, &dialog);
    buttons->button(QDialogButtonBox::Close)->setText(QStringLiteral("关闭"));
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    layout->addWidget(buttons);
    dialog.exec();
}

void SearchPage::importData()
{
    const QString path = QFileDialog::getOpenFileName(this, QStringLiteral("导入数据"),
        {}, QStringLiteral("JSON 数据包 (*.json)"));
    if (path.isEmpty()) {
        return;
    }
    auto service=dynamic_cast<AdScale::RecordService*>(records_);
    if(!service){showMessage("当前模式不支持导入");return;}
    bool blocked=false;
    const auto result=service->reviewImport(path,[&](const auto &s,const auto &issues){
        QDialog preview(this);
        preview.setWindowTitle("导入预览");
        auto layout=new QVBoxLayout(&preview);
        auto info=new QLabel(QString("待新增　医院 %1 家　患者 %2 位　评估 %3 份\n重复 %4 项　冲突 %5 项")
            .arg(s.hospitalCount).arg(s.patientCount).arg(s.assessmentCount).arg(s.skippedObjectCount).arg(issues.size()));
        layout->addWidget(info);
        blocked=!issues.isEmpty();
        if(blocked){
            auto detail=new QPlainTextEdit;
            detail->setReadOnly(true);
            QStringList rows;
            for(const auto &item:issues){
                const auto type=item.field.section('.',0,0);
                auto id=item.field.section('.',1);
                if(type=="patients")id=id.section('.',0,0);
                QString label=type=="hospitals"?"医院编号":type=="patients"?"患者编号":"评估编号";
                rows<<label+"　"+id.simplified()+"\n"+item.message;
            }
            detail->setPlainText(rows.join("\n\n"));
            detail->setStyleSheet("QPlainTextEdit{background:#fff9ef;color:#674017;border:1px solid #e9cd9d;padding:8px}");
            layout->addWidget(detail);
            auto notice=new QLabel("整包未写入，本地数据未变更。请核对来源和编号后重新导入。");
            notice->setWordWrap(true);
            layout->addWidget(notice);
            const auto available=screen()->availableGeometry().size()-QSize(40,90);
            const int lines=qMin(12,int(issues.size())*5);
            preview.resize(QSize(550,155+lines*detail->fontMetrics().lineSpacing()).boundedTo(available));
        }
        auto buttons=new QDialogButtonBox;
        buttons->addButton(blocked?"关闭":"取消",QDialogButtonBox::RejectRole)->setDefault(true);
        if(!blocked)buttons->addButton("确认导入",QDialogButtonBox::AcceptRole);
        layout->addWidget(buttons);
        connect(buttons,&QDialogButtonBox::accepted,&preview,&QDialog::accept);
        connect(buttons,&QDialogButtonBox::rejected,&preview,&QDialog::reject);
        return preview.exec()==QDialog::Accepted && !blocked;
    });
    if(blocked){showMessage("存在冲突，整包未写入。");return;}
    if (!result.ok()) {
        showMessage(result.message);
        return;
    }
    const auto& imported = *result.data;
    const bool refreshed = refresh();
    QString message = QStringLiteral("导入完成。新增医院 %1 家、患者 %2 位、记录 %3 份，跳过相同对象 %4 个。")
        .arg(imported.hospitalCount).arg(imported.patientCount)
        .arg(imported.assessmentCount).arg(imported.skippedObjectCount);
    if (!refreshed) {
        message += QStringLiteral("结果刷新失败。") + message_->text();
    }
    showMessage(message);
}

void SearchPage::exportData(ExportFormat format)
{
    if (!appliedFilter_) {
        return;
    }
    const bool excel = format == ExportFormat::Excel;
    const QString suffix = excel ? QStringLiteral("xlsx") : QStringLiteral("json");
    const QString fileType = excel ? QStringLiteral("Excel 工作簿 (*.xlsx)")
                                   : QStringLiteral("JSON 数据包 (*.json)");
    QFileDialog dialog(this, QStringLiteral("导出查询结果"), {}, fileType);
    dialog.setAcceptMode(QFileDialog::AcceptSave);
    dialog.setDefaultSuffix(suffix);
    dialog.selectFile(QStringLiteral("ad-scale-export-%1.%2")
        .arg(QDate::currentDate().toString(Qt::ISODate), suffix));
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }
    const auto filePath = dialog.selectedFiles().constFirst();
    if (excel && !filePath.endsWith(QStringLiteral(".xlsx"), Qt::CaseInsensitive)) {
        showMessage(QStringLiteral("Excel 文件名应以 .xlsx 结尾。"));
        return;
    }
    const auto result = excel ? reports_->exportExcel(*appliedFilter_, filePath)
                              : reports_->exportData(*appliedFilter_, filePath);
    if (!result.ok()) {
        showMessage(result.message);
        return;
    }
    const auto& exported = *result.data;
    showMessage(QStringLiteral("导出完成。医院 %1 家、患者 %2 位、记录 %3 份。")
        .arg(exported.hospitalCount).arg(exported.patientCount).arg(exported.assessmentCount));
}

void SearchPage::setExportEnabled(bool enabled)
{
    exportJsonButton_->setEnabled(enabled);
    exportExcelButton_->setEnabled(enabled);
    if(auto b=findChild<QPushButton*>("publicExport"))b->setEnabled(enabled);
}

void SearchPage::showMessage(const QString& message)
{
    const bool empty=table_->rowCount()==0 && !message.isEmpty();
    placeholder_->setText(empty?message:QString());
    placeholder_->setVisible(empty);
    message_->setText(empty?QString():message);
}
