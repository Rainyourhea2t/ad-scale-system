#pragma once
#include <QString>
inline QString workstationTheme(){
    const QString accent="#14757b", canvas="#f2f5f7", ink="#213e50";
    return QString::fromLatin1(R"(
    QWidget {font-family:"Microsoft YaHei";font-size:14px;color:%3}
    QMainWindow,QStackedWidget#workspacePages {background:%2}
    QFrame#topbar {background:#163f53}
    QLabel#brand,QLabel#user {color:white}
    QLabel#brand,QLabel#name {font-size:18px;font-weight:600}
    QLabel#heading {font-size:23px;font-weight:600}
    QLabel#sub {font-size:15px;font-weight:600}
    QLabel#foot {background:white;padding:7px 20px;color:#486674}
    QLabel#hint,QLabel#group {color:#647b87;font-size:13px}
    QLabel#group {padding:16px 12px 6px}
    QFrame#rail,QFrame#panel {background:white;border:1px solid #dce5e9}
    QLineEdit,QComboBox,QDateEdit,QPushButton {background:white;border:1px solid #cbd9df;border-radius:4px;padding:7px 12px;min-height:19px}
    QLineEdit:focus,QComboBox:focus {border-color:#187580}
    QPushButton:hover {background:#e9f3f4}
    QPushButton#menu {background:#163f53;color:white;border:0;font-size:19px}
    QPushButton#primary {background:%1;color:white;border-color:%1;font-weight:600}
    QPushButton#primary:hover {background:#105f67}
    QPushButton#nav {text-align:left;padding:11px 16px;border:none}
    QPushButton#nav:checked {background:#dff1f1;color:#08636b;border-left:3px solid #187580;font-weight:600}
    QPushButton:disabled {background:#ecf1f3;color:#8498a1}
    QTableWidget,QListWidget {border:1px solid #dce5e9;background:white;outline:none;selection-color:#075b62;selection-background-color:#dff1f1}
    QTableWidget::item {padding:5px 10px;border-bottom:1px solid #edf1f3}
    QTableWidget::item:hover,QListWidget::item:hover {background:#eff7f8}
    QHeaderView::section {background:#e6eef2;color:#425e70;border:none;padding:11px 9px;font-weight:600}
    QListWidget::item {padding:10px 8px;border-bottom:1px solid #edf1f3}
    )").arg(accent,canvas,ink);
}
