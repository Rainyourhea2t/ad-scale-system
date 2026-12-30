#pragma once
inline constexpr auto entryStyle = R"QSS(
QDialog#workspace, QWidget#workspace QWidget {font:14px "Microsoft YaHei"; color:#24272d; background:#fff}
QWidget#workspace QWidget#top, QWidget#top QLabel {background:#f5f6f8;color:#202429}
QWidget#top QLabel#brand {font-size:19px;font-weight:bold}
QWidget#workspace QWidget#aside, QWidget#aside QLabel {background:white}
QWidget#workspace QLabel#title {font-size:21px;font-weight:bold}
QWidget#workspace QLabel#h {font-weight:bold;font-size:16px}
QWidget#workspace QLabel#muted {color:#526b7a;font-size:13px}
QWidget#workspace QLabel#count {font-size:22px;color:#087779;font-weight:bold}
QWidget#workspace QLabel#error {color:#a14127;padding:5px}
QWidget#workspace QLabel#section {background:white;color:#24272d;padding:10px 0 4px;font-weight:bold;font-size:16px;border-top:1px solid #dce5ea}
QWidget#workspace QListWidget {background:white;border:none;border-right:1px solid #d8e3e8;outline:none}
QListWidget::item {padding:9px 10px;border-left:3px solid transparent}
QListWidget::item:disabled {color:#536e7c;font-weight:bold;padding-top:18px}
QListWidget::item:hover {background:#e7eff2}
QListWidget::item:selected {background:#def4ef;color:#08636b;border-left:3px solid #148288}
QWidget#workspace QLineEdit,QWidget#workspace QComboBox,QWidget#workspace QDateEdit,QWidget#workspace QPushButton {
border:1px solid #d4d9e0;border-radius:4px;min-height:32px;padding:0 7px;selection-background-color:#097e85;placeholder-text-color:#637685}
QWidget#workspace QProgressBar::chunk {background:#007f76}

QWidget#workspace QLineEdit:focus,QWidget#workspace QComboBox:focus,QWidget#workspace QPushButton:focus {border:1px solid #087f85;background:#f1fbfc}
QWidget#workspace QPushButton:hover {background:#eaf6f7;border-color:#10868a}
QWidget#workspace QPushButton:checked,QDialog#workspace QDialogButtonBox QPushButton#primary {background:#007f76;color:white;border-color:#007f76}
QDialog#workspace QDialogButtonBox QPushButton#primary:hover {background:#075965}
QWidget#workspace QPushButton:disabled,QWidget#workspace QLineEdit:disabled,QWidget#workspace QComboBox:disabled {color:#677884;background:#f1f4f6}
QWidget#workspace QProgressBar {background:#d8e5e9;border:none}
QProgressBar::chunk {background:#007f76}
QWidget#workspace QWidget#footer {border-top:1px solid #d2dfe6}
QWidget#workspace QDialogButtonBox QPushButton {min-width:84px}
QDialog#workspace {background:#ffffff}
QWidget#workspace QWidget#paper,QWidget#workspace QWidget#aside {border:none;background:white}
QWidget#workspace QWidget#context {background:white;border-bottom:1px solid #e4eaed}
QWidget#workspace QLabel#activeNav {font-weight:bold;border-bottom:3px solid #62bfc3;padding:6px 16px}
QWidget#workspace QLabel#fieldState {background:#edf3f4;color:#405966;border-radius:3px;font-size:13px;padding:1px 6px}
QWidget#workspace QLineEdit[quickScore="true"] {background:#f4f7f8;border:1px solid #d3dfe4;color:#405966;padding:3px}
QWidget#workspace QLineEdit[quickScore="true"]:focus {background:white;border:1px solid #087f76;color:#153d39}
QWidget#workspace QPushButton:checked {background:#007f76;color:white;border:1px solid #007f76;font-weight:bold}
QWidget#workspace QWidget#aside QPushButton:enabled {border-color:#92bfb9;color:#07665e}
)QSS";
