#pragma once
inline constexpr auto entryStyle = R"QSS(
QDialog#workspace, QWidget#workspace QWidget {font:14px "Microsoft YaHei"; color:#213e50; background:#fff}
QWidget#workspace QWidget#top, QWidget#top QLabel {background:#163f53;color:white}
QWidget#top QLabel#brand {font-size:19px;font-weight:bold}
QWidget#workspace QWidget#aside, QWidget#aside QLabel {background:white}
QWidget#workspace QLabel#title {font-size:21px;font-weight:bold}
QWidget#workspace QLabel#h {font-weight:bold;font-size:16px}
QWidget#workspace QLabel#muted {color:#526b7a;font-size:13px}
QWidget#workspace QLabel#count {font-size:22px;color:#087779;font-weight:bold}
QWidget#workspace QLabel#error {color:#a14127;padding:5px}
QWidget#workspace QLabel#section {background:white;color:#213e50;padding:10px 0 4px;font-weight:bold;font-size:16px;border-top:1px solid #dce5ea}
QWidget#workspace QListWidget {background:white;border:none;border-right:1px solid #d8e3e8;outline:none}
QListWidget::item {padding:9px 10px;border-left:3px solid transparent}
QListWidget::item:disabled {color:#536e7c;font-weight:bold;padding-top:18px}
QListWidget::item:hover {background:#e7eff2}
QListWidget::item:selected {background:#d6eeef;color:#08636b;border-left:3px solid #148288}
QWidget#workspace QLineEdit,QWidget#workspace QComboBox,QWidget#workspace QDateEdit,QWidget#workspace QPushButton {
border:1px solid #bfced6;border-radius:4px;min-height:32px;padding:0 7px;selection-background-color:#097e85;placeholder-text-color:#637685}
QWidget#workspace QProgressBar::chunk {background:#12888b}

QWidget#workspace QLineEdit:focus,QWidget#workspace QComboBox:focus,QWidget#workspace QPushButton:focus {border:1px solid #087f85;background:#f1fbfc}
QWidget#workspace QPushButton:hover {background:#eaf6f7;border-color:#10868a}
QWidget#workspace QPushButton:checked,QDialog#workspace QDialogButtonBox QPushButton#primary {background:#08777e;color:white;border-color:#08777e}
QDialog#workspace QDialogButtonBox QPushButton#primary:hover {background:#075965}
QWidget#workspace QPushButton:disabled,QWidget#workspace QLineEdit:disabled,QWidget#workspace QComboBox:disabled {color:#677884;background:#f1f4f6}
QWidget#workspace QProgressBar {background:#d8e5e9;border:none}
QProgressBar::chunk {background:#12888b}
QWidget#workspace QWidget#footer {border-top:1px solid #d2dfe6}
QWidget#workspace QDialogButtonBox QPushButton {min-width:84px}
QDialog#workspace {background:#f2f5f7}
QWidget#workspace QWidget#paper,QWidget#workspace QWidget#aside {border:1px solid #d9e2e7;border-radius:7px;background:white}
QWidget#workspace QWidget#context {background:white;border-bottom:1px solid #e4eaed}
QWidget#workspace QLabel#activeNav {font-weight:bold;border-bottom:3px solid #62bfc3;padding:6px 16px}
QWidget#workspace QPushButton:checked {background:#e5f3f4;color:#166d78;border:1px solid #288890;font-weight:bold}
)QSS";
