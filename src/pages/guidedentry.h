#pragma once
#include "pages/notice.h"
#include "research.h"
#include <QtWidgets>

// Use the editor's actual controls so that zero, NA and unanswered stay distinct.
class EntryPopup : public QDialog {
protected:
    EntryPopup(QWidget *owner,bool quickReturn):QDialog(owner),demo(quickReturn){}
    const bool demo;
    void reject() override {
        if(demo){accept();return;}
        QInputDialog prompt(this);
        prompt.setWindowTitle("交回评估员");
        prompt.setLabelText("请评估员输入当前账号密码");
        prompt.setTextEchoMode(QLineEdit::Password);
        prompt.setOkButtonText("确认交回");
        prompt.setCancelButtonText("继续填写");
        if(!prompt.exec())return;
        try {
            if (Research::confirmOperator(prompt.textValue())) { accept(); return; }
        } catch (const QString &) {}
        Notice::warning(this,"暂未返回","无法确认当前账号，请评估员重试。");
    }
};
