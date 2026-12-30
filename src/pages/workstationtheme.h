#pragma once
#include <QString>
#include <QColor>
inline QString workstationTheme(){
    const QString accent="#007f76", canvas="#ffffff", ink="#24272d";
    return QString::fromLatin1(R"(
    QWidget {font-family:"Microsoft YaHei";font-size:14px;color:%3}
    QMainWindow,QStackedWidget#workspacePages {background:%2}
    QDialog,QMessageBox,QScrollArea {background:white}
    QLabel#brand,QLabel#name {font-size:19px;font-weight:600;color:#17191c}
    QLabel#heading {font-size:26px;font-weight:700;color:#17191c}
    QLabel#logo {background:%1;color:white;font-size:22px;font-weight:700;border-radius:9px}
    QLabel#number {color:%1;font-size:31px;font-weight:700}
    QFrame#rail,QWidget#navigation {background:#f5f6f8;border:0}
    QFrame#rail {border-right:1px solid #e5e7eb}
    QFrame#divider {border:0;border-bottom:1px solid #e1e4e9}
    QFrame#panel {background:white;border:none}
    QMenu {background:white;border:1px solid #dedfe4;padding:5px}
    QMenu::item {padding:8px 18px;border-radius:5px}
    QMenu::item:selected {background:#e3f5f1;color:#076860}
    QTabWidget::pane {border:0;border-top:1px solid #e0e4e8}
    QTabBar::tab {background:white;color:#525860;padding:10px 16px;border-bottom:3px solid transparent}
    QTabBar::tab:selected {color:%1;border-bottom-color:%1;font-weight:600}
    QPushButton#helpCenter {background:transparent;border:none;text-align:left;padding:8px}
    QPushButton#helpCenter:hover {background:#e5ebee}
    QLabel#siteLabel {color:#505964;font-size:13px;padding:2px 0}
    QPushButton#site {background:transparent;text-align:left;border:none;padding:2px 20px 2px 0;font-size:13px;color:#364451}
    QPushButton#site::menu-indicator {image:url(:/chevron.xpm);subcontrol-position:right center;right:6px}
    QPushButton#site:hover,QPushButton#site:pressed {background:#d9f2ed;color:#006f68}
    QPushButton#accountMenu,QPushButton#plain {background:transparent;border:none;text-align:left;padding:9px}
    QPushButton#accountMenu:hover,QPushButton#plain:hover {background:#e7eaed}
    QPushButton#accountMenu::menu-indicator {subcontrol-position:right center;right:6px}
    QDialogButtonBox QPushButton:default {background:%1;color:white;border-color:%1}
    QScrollBar:vertical {background:transparent;width:9px;margin:0}
    QScrollBar::handle:vertical {background:#cdd3da;min-height:26px;border-radius:4px}
    QScrollBar::add-line:vertical,QScrollBar::sub-line:vertical {height:0}
    QLabel#sub {font-size:15px;font-weight:600}
    QLabel#foot {background:white;padding:7px 20px;color:#486674}
    QLabel#hint,QLabel#group {color:#606974;font-size:13px;font-weight:400}
    QLabel#group {padding:9px 12px 4px}
    QComboBox QAbstractItemView {background:white;selection-background-color:#dbf3ee;selection-color:#125c56}
    QLineEdit,QComboBox,QDateEdit,QSpinBox,QPushButton {background:white;border:1px solid #cbd9df;border-radius:4px;padding:7px 12px;min-height:19px}
    QComboBox {padding-right:24px}
    QComboBox::drop-down,QDateEdit::drop-down {width:23px;border:none;background:transparent}
    QComboBox::down-arrow,QDateEdit::down-arrow {image:url(:/chevron.xpm);width:12px;height:7px}
    QComboBox:hover,QDateEdit:hover {border-color:#5d9893}
    QPushButton#link:disabled,QPushButton#primary:disabled {color:#66747c;background:#eef1f3;border-color:transparent}
    QLineEdit:focus,QComboBox:focus {border-color:#187580}
    QPushButton:hover {background:#e9f3f4}
    QPushButton#menu {background:transparent;color:#505965;border:0;padding:3px}
    QPushButton#primary {background:%1;color:white;border-color:%1;font-weight:600}
    QPushButton#primary:hover {background:#105f67}
    QPushButton#view {background:transparent;color:#526577;border:0;border-bottom:3px solid transparent;border-radius:0;padding:9px 12px}
    QPushButton#view:hover {background:#eaf1f4}
    QPushButton#view:checked {color:#09685f;font-weight:600;border-bottom-color:#007f76}
    QPushButton#link {background:transparent;border:1px solid transparent;color:#086961;padding:4px 8px;font-weight:600}
    QPushButton#link:hover {background:#e0f3ef}
    QPushButton:focus,QPushButton#link:focus,QPushButton#view:focus {border:1px solid #007f76}
    QPushButton#metric {background:white;border:0;border-bottom:3px solid #91c5c6;font-size:17px;font-weight:600;color:#145b64}
    QPushButton#metric:hover {background:#e2f3f3}
    QTextBrowser,QPlainTextEdit,QTextEdit {background:white;border:1px solid #dce0e6;border-radius:5px;padding:6px}
    QPushButton#nav {background:transparent;text-align:left;padding:9px 12px;border:1px solid transparent;border-radius:7px}
    QPushButton#nav:hover {background:#e9edef}
    QPushButton#nav:focus {border-color:#14757b}
    QPushButton#nav:checked {background:#d9f2ed;color:#006f68;font-weight:600}
    QPushButton:disabled {background:#ecf1f3;color:#8498a1}
    QTableView,QListView,QTreeView {outline:none}
    QTableWidget#workQueue::item:disabled {color:#172b3a;background:white}
    QTableWidget,QListWidget {border:0;background:white;selection-color:#075b62;selection-background-color:#e0f3ef}
    QTableWidget::item {padding:5px 10px;border-bottom:1px solid #edf1f3}
    QTableWidget::item:selected {background:#e0f3ef;color:#143b38}
    QTableWidget#workQueue::item:!selected:hover {background:transparent}
    QTableWidget::item:!selected:hover,QListWidget::item:hover {background:#eff7f8}
    QHeaderView::section {background:white;color:#525965;border:none;border-bottom:1px solid #dfe3e8;padding:11px 9px;font-weight:600}
    QListWidget::item {padding:10px 8px;border-bottom:1px solid #edf1f3}
    QListWidget#taskScales {outline:none}
    QListWidget#taskScales::item {border-left:3px solid transparent;padding:9px 10px}
    QListWidget#taskScales::item:selected {background:#def3ee;color:#075c55;border-left:3px solid #007f76}
    QListWidget#taskScales::item:selected:hover {background:#d2eee8}
    QLabel#resultSummary {color:#46535e;padding:5px 0}
    QLabel#queryPlaceholder {color:#485d69;font-size:15px;padding:16px}
    )").arg(accent,canvas,ink);
}

inline QColor statusInk(const QString &v){
    if(v=="已归档" || v=="已到诊")return QColor("#166534");
    if(v=="填写中")return QColor("#00746d");
    if(v=="未开始" || v=="已取消")return QColor("#526577");
    if(v=="待审核" || v=="更正中" || v=="待提交" || v=="待归档")return QColor("#92400e");
    if(v=="退回修改" || v=="逾期")return QColor("#b42318");
    return {};
}

#include <QtWidgets>

// Paint state separately so that the selection highlight never masks it.
class StatusDelegate final : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    void paint(QPainter *p,const QStyleOptionViewItem &option,const QModelIndex &index)const override{
        const QString label=index.data().toString();
        const auto color=statusInk(label);
        if(!color.isValid()){QStyledItemDelegate::paint(p,option,index);return;}
        QStyleOptionViewItem opt(option);
        initStyleOption(&opt,index);
        opt.text.clear();
        const auto style=opt.widget?opt.widget->style():QApplication::style();
        style->drawControl(QStyle::CE_ItemViewItem,&opt,p,opt.widget);
        p->save();
        p->setClipRect(opt.rect);
        p->setRenderHint(QPainter::Antialiasing);
        const int h=opt.fontMetrics.height()+6;
        QRect rect(opt.rect.left()+9,opt.rect.center().y()-h/2,opt.fontMetrics.horizontalAdvance(label)+18,h);
        p->setPen(Qt::NoPen);
        QColor fill=color;fill.setAlpha(23);p->setBrush(fill);
        p->drawRoundedRect(rect,5,5);
        p->setPen(color);p->setFont(opt.font);
        p->drawText(rect,Qt::AlignCenter,label);
        p->restore();
    }
};

// A second line keeps the identifier visible without a separate column.
class IdentityDelegate final : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    void paint(QPainter *p,const QStyleOptionViewItem &option,const QModelIndex &idx)const override{
        QStyleOptionViewItem o(option);initStyleOption(&o,idx);
        const auto title=o.text;o.text.clear();
        o.widget->style()->drawControl(QStyle::CE_ItemViewItem,&o,p,o.widget);
        p->save();p->setClipRect(o.rect);
        auto area=o.rect.adjusted(10,0,-5,0);
        if(idx.data(Qt::UserRole+4).toBool() && area.width()>134){
            const QColor hue=QColor::fromHsv((idx.row()*79+165)%360,110,115);
            p->setRenderHint(QPainter::Antialiasing);
            auto bg=hue;bg.setAlpha(32);p->setBrush(bg);p->setPen(Qt::NoPen);
            QRect circle(area.left(),area.center().y()-17,34,34);
            p->drawEllipse(circle);p->setPen(hue);
            p->drawText(circle,Qt::AlignCenter,title.startsWith("演示人员 ")?title.section(' ',-1):title.left(1));area.adjust(44,0,0,0);
        }
        auto font=o.font;font.setBold(true);p->setFont(font);p->setPen(QColor("#202329"));
        p->drawText(area.adjusted(0,0,0,-20),Qt::AlignVCenter,p->fontMetrics().elidedText(title,Qt::ElideRight,area.width()));
        font.setBold(false);font.setPixelSize(13);p->setFont(font);p->setPen(QColor("#586270"));
        p->drawText(area.adjusted(0,21,0,0),Qt::AlignVCenter,p->fontMetrics().elidedText(idx.data(Qt::UserRole+3).toString(),Qt::ElideRight,area.width()));
        p->restore();
    }
};

class ProgressDelegate final : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    void paint(QPainter *p,const QStyleOptionViewItem &option,const QModelIndex &idx)const override{
        QStyleOptionViewItem o(option);initStyleOption(&o,idx);
        const auto value=o.text.simplified().remove(' ');o.text.clear();
        o.widget->style()->drawControl(QStyle::CE_ItemViewItem,&o,p,o.widget);
        p->save();p->setClipRect(o.rect);p->setRenderHint(QPainter::Antialiasing);
        const int width=qMin(98,o.rect.width()-o.fontMetrics.horizontalAdvance(value)-32);
        QRect bar(o.rect.left()+10,o.rect.center().y()-4,qMax(0,width),9);
        p->setPen(Qt::NoPen);p->setBrush(QColor("#e9ecef"));p->drawRoundedRect(bar,4,4);
        auto fill=bar;fill.setWidth(bar.width()*value.section('/',0,0).toInt()/qMax(1,value.section('/',1).toInt()));
        p->setBrush(QColor("#00857a"));p->drawRoundedRect(fill,4,4);
        p->setFont(o.font);p->setPen(QColor("#27292d"));
        p->drawText(o.rect.adjusted(bar.width()+18,0,0,0),Qt::AlignVCenter,value);p->restore();
    }
};
