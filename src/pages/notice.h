#pragma once
#include <QtWidgets>

namespace Notice {
// Non-blocking feedback belongs to the owning window and expires with it.
inline void toast(QWidget *owner, const QString &message){
    auto host=owner->window();
    if(auto old=host->findChild<QLabel*>("transientNotice",Qt::FindDirectChildrenOnly))old->hide();
    auto label=new QLabel(host);label->setObjectName("transientNotice");
    label->setAttribute(Qt::WA_TransparentForMouseEvents);
    label->setTextFormat(Qt::PlainText);label->setText(message);
    label->setStyleSheet("QLabel{background:#125952;color:white;padding:10px 18px;border-radius:7px;}");
    label->adjustSize();label->move(qMax(0,(host->width()-label->width())/2),20);
    label->show();label->raise();
    QTimer::singleShot(2500,label,&QObject::deleteLater);
}
using Button=QMessageBox::StandardButton;

// Keep Qt's modal handling, accessibility, keyboard defaults and standard button IDs.
inline Button show(QWidget *parent,QMessageBox::Icon kind,const QString &title,const QString &body,
                   QMessageBox::StandardButtons buttons,Button preferred){
    QMessageBox box(parent);
    box.setOption(QMessageBox::Option::DontUseNativeDialog);
    box.setWindowFlag(Qt::FramelessWindowHint);
    box.setWindowTitle(title);
    box.setAccessibleName(title);
    box.setTextFormat(Qt::PlainText);
    box.setText(title);
    box.setInformativeText(body);
    box.setStandardButtons(buttons);
    const bool question=kind==QMessageBox::Question;
    const bool destructive=title.contains("恢复") || title.contains("放弃") || title=="保存失败";
    const QColor tone=kind==QMessageBox::Critical || destructive ? "#b42318" :
                      kind==QMessageBox::Warning ? "#94550b" : "#007f76";
    QPixmap mark(72,72);mark.fill(Qt::transparent);mark.setDevicePixelRatio(2);
    QPainter painter(&mark);painter.setRenderHint(QPainter::Antialiasing);
    auto tint=tone;tint.setAlpha(24);painter.setBrush(tint);painter.setPen(Qt::NoPen);
    painter.drawEllipse(QRectF(0,0,36,36));painter.setBrush(Qt::NoBrush);
    painter.setPen(QPen(tone,1.8,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
    painter.drawEllipse(QPointF(18,18),10,10);
    if(question){
        QPainterPath path;path.moveTo(15,15);path.cubicTo(15,10.5,23,11,21,16);
        path.cubicTo(20,18,18,17.5,18,20);painter.drawPath(path);
        painter.drawPoint(18,23);
    }else if(kind==QMessageBox::Information){
        painter.drawPoint(18,13);painter.drawLine(18,17,18,23);
    }else{
        painter.drawLine(18,13,18,19);painter.drawPoint(18,23);
    }
    painter.end();box.setIconPixmap(mark);
    if(auto ok=box.button(QMessageBox::Ok))ok->setText("确定");
    if(auto yes=box.button(QMessageBox::Yes)){
        const QMap<QString,QString> verbs{{"确认归档","确认归档"},{"确认到诊","确认到诊"},
            {"确认恢复","恢复备份"},{"切换量表","切换量表"},{"确认提交","确认提交"},
            {"放弃修改？","放弃修改"},{"保存失败","放弃并关闭"},{"退出登录","退出登录"}};
        yes->setText(verbs.value(title,"确认"));
    }
    if(auto no=box.button(QMessageBox::No))no->setText("取消");
    box.setDefaultButton(preferred);
    auto primary=box.button(question?QMessageBox::Yes:QMessageBox::Ok);
    if(primary)primary->setObjectName("noticeConfirm");
    const int width=qBound(185,box.screen()->availableGeometry().width()-140,314);
    box.setStyleSheet(QString(R"(
        QMessageBox {background:white;border:1px solid #cbd8df}
        QLabel {background:transparent;color:#40566a;font:14px "Microsoft YaHei";padding:0}
        QLabel#qt_msgbox_label {font-size:18px;font-weight:600;color:#24272d;min-width:%1px;padding:4px 0 2px}
        QLabel#qt_msgbox_informativelabel {min-width:%1px;padding:2px 0 14px}
        QPushButton {background:white;border:1px solid #cbd8df;border-radius:5px;padding:7px 15px;
                     font:14px "Microsoft YaHei";min-width:56px;color:#253f51;min-height:20px}
        QPushButton:hover {background:#f1f6f7}
        QPushButton:focus {border-color:#007f76}
        QPushButton#noticeConfirm {background:%2;color:white;border-color:%2}
        QPushButton#noticeConfirm:hover {background:%3}
    )").arg(width).arg(destructive?"#b42318":"#007f76",destructive?"#922018":"#105f59"));
    box.layout()->setContentsMargins(24,22,24,20);
    box.layout()->setSpacing(10);
    box.exec();
    return box.standardButton(box.clickedButton());
}
inline Button question(QWidget *parent,const QString &title,const QString &body,
        QMessageBox::StandardButtons buttons=QMessageBox::Yes|QMessageBox::No,Button preferred=QMessageBox::No){
    return show(parent,QMessageBox::Question,title,body,buttons,preferred);
}
inline void warning(QWidget *parent,const QString &title,const QString &body){
    show(parent,QMessageBox::Warning,title,body,QMessageBox::Ok,QMessageBox::Ok);
}
inline void critical(QWidget *parent,const QString &title,const QString &body){
    show(parent,QMessageBox::Critical,title,body,QMessageBox::Ok,QMessageBox::Ok);
}
inline void information(QWidget *parent,const QString &title,const QString &body){
    show(parent,QMessageBox::Information,title,body,QMessageBox::Ok,QMessageBox::Ok);
}
}
