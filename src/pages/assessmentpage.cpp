#include "assessmentpage.h"
#include <QLabel>
#include <QFont>
#include <QLineEdit>
#include <QDateEdit>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QJsonDocument>
#include <QMessageBox>
#include <QPushButton>
#include <QDate>
#include <QVBoxLayout>
#include <QScrollArea>
#include <QStringList>

AssessmentPage::AssessmentPage(QWidget* parent, AdScale::IRecordService* service) : QWidget(parent), service_(service)
{
    //按 Excel「量表清单」原文填写
    //注意：A1 性别、A3 出生日期属于 PatientInput，已放在患者页，这里不重复。
    defs_ = {
        {QStringLiteral("A2"), QStringLiteral("年龄"), QStringLiteral("数字"),
         {}, true, 0.0, 120.0, 0},
        {QStringLiteral("A4"), QStringLiteral("身高（cm）"), QStringLiteral("数字"),
         {}, false, 30.0, 250.0, 1},
        {QStringLiteral("A5"), QStringLiteral("体重（kg）"), QStringLiteral("数字"),
         {}, false, 10.0, 300.0, 1},
        {QStringLiteral("A6"), QStringLiteral("受教育程度（年）"), QStringLiteral("数字"),
         {}, true, 0.0, 30.0, 0},
        {QStringLiteral("A7"), QStringLiteral("职业"), QStringLiteral("单选"),
         {{QStringLiteral("1 干部"), QStringLiteral("1")},
          {QStringLiteral("2 工人"), QStringLiteral("2")},
          {QStringLiteral("3 农民"), QStringLiteral("3")},
          {QStringLiteral("4 个体商业人员"), QStringLiteral("4")},
          {QStringLiteral("5 其他"), QStringLiteral("5")}},
         false, 0, 0, 0},
        {QStringLiteral("A7.1"), QStringLiteral("工作性质"), QStringLiteral("单选"),
         {{QStringLiteral("1 脑力劳动者"), QStringLiteral("1")},
          {QStringLiteral("2 体力劳动者"), QStringLiteral("2")},
          {QStringLiteral("3 脑力+体力"), QStringLiteral("3")},
          {QStringLiteral("4 其他"), QStringLiteral("4")}},
         false, 0, 0, 0},
        {QStringLiteral("A8"), QStringLiteral("婚姻状况"), QStringLiteral("单选"),
         {{QStringLiteral("1 已婚（配偶健在）"), QStringLiteral("1")},
          {QStringLiteral("2 未婚"), QStringLiteral("2")},
          {QStringLiteral("3 离异"), QStringLiteral("3")},
          {QStringLiteral("4 丧偶"), QStringLiteral("4")},
          {QStringLiteral("5 再婚"), QStringLiteral("5")}},
         true, 0, 0, 0},
        {QStringLiteral("A9.1"), QStringLiteral("近一年和谁住"), QStringLiteral("单选"),
         {{QStringLiteral("1 一个人住"), QStringLiteral("1")},
          {QStringLiteral("2 和家人一起住"), QStringLiteral("2")}},
         true, 0, 0, 0},
        {QStringLiteral("A9.3"), QStringLiteral("有无健在兄弟姐妹"), QStringLiteral("单选"),
         {{QStringLiteral("1 无"), QStringLiteral("1")},
          {QStringLiteral("2 有"), QStringLiteral("2")}},
         true, 0, 0, 0},
        {QStringLiteral("A9.4"), QStringLiteral("关系密切的朋友数量"), QStringLiteral("单选"),
         {{QStringLiteral("1 一个也没有"), QStringLiteral("1")},
          {QStringLiteral("2 1-2 个"), QStringLiteral("2")},
          {QStringLiteral("3 3-5 个"), QStringLiteral("3")},
          {QStringLiteral("4 6 个及以上"), QStringLiteral("4")}},
         true, 0, 0, 0},
        {QStringLiteral("A9.5"), QStringLiteral("与邻居关系"), QStringLiteral("单选"),
         {{QStringLiteral("1 从不关心"), QStringLiteral("1")},
          {QStringLiteral("2 偶尔关心"), QStringLiteral("2")},
          {QStringLiteral("3 有些关心"), QStringLiteral("3")},
          {QStringLiteral("4 大多数关心"), QStringLiteral("4")}},
         true, 0, 0, 0},
        {QStringLiteral("A10"), QStringLiteral("病例来源"), QStringLiteral("单选"),
         {{QStringLiteral("1 社区"), QStringLiteral("1")},
          {QStringLiteral("2 医院"), QStringLiteral("2")}},
         true, 0, 0, 0},
        {QStringLiteral("PHONE1"), QStringLiteral("手机号码1"), QStringLiteral("文本"),
         {}, false, 0, 0, 0},
        {QStringLiteral("PHONE2"), QStringLiteral("手机号码2"), QStringLiteral("文本"),
         {}, false, 0, 0, 0},
        {QStringLiteral("WX"), QStringLiteral("微信号"), QStringLiteral("文本"),
         {}, false, 0, 0, 0},
        {QStringLiteral("B1"), QStringLiteral("是否有脑血管病史"), QStringLiteral("单选"),
         {{QStringLiteral("1 是"), QStringLiteral("1")},
          {QStringLiteral("2 否"), QStringLiteral("2")}},
         true, 0, 0, 0},
        {QStringLiteral("B1.1"), QStringLiteral("脑血管病患病年限"), QStringLiteral("数字"),
         {}, false, 0.0, 120.0, 0},
        {QStringLiteral("B1.2"), QStringLiteral("脑血管病类型"), QStringLiteral("单选"),
         {{QStringLiteral("1 多发脑梗死"), QStringLiteral("1")},
          {QStringLiteral("2 关键部位梗死"), QStringLiteral("2")},
          {QStringLiteral("3 腔隙性脑梗死白质变性"), QStringLiteral("3")},
          {QStringLiteral("4 脑出血"), QStringLiteral("4")},
          {QStringLiteral("5 其他"), QStringLiteral("5")}},
         false, 0, 0, 0},
        {QStringLiteral("B1.3"), QStringLiteral("脑血管病是否规律服药"), QStringLiteral("单选"),
         {{QStringLiteral("1 是"), QStringLiteral("1")},
          {QStringLiteral("2 否"), QStringLiteral("2")}},
         false, 0, 0, 0},
        {QStringLiteral("B1.4"), QStringLiteral("脑血管病病情是否稳定"), QStringLiteral("单选"),
         {{QStringLiteral("1 是"), QStringLiteral("1")},
          {QStringLiteral("2 否"), QStringLiteral("2")}},
         false, 0, 0, 0},
        {QStringLiteral("B1.5"), QStringLiteral("脑血管病是否导致急性认知障碍"), QStringLiteral("单选"),
         {{QStringLiteral("1 是"), QStringLiteral("1")},
          {QStringLiteral("2 否"), QStringLiteral("2")}},
         false, 0, 0, 0},
        {QStringLiteral("B2"), QStringLiteral("是否有高血压病史"), QStringLiteral("单选"),
         {{QStringLiteral("1 是"), QStringLiteral("1")},
          {QStringLiteral("2 否"), QStringLiteral("2")}},
         true, 0, 0, 0},
        {QStringLiteral("B2.1"), QStringLiteral("高血压患病年限"), QStringLiteral("数字"),
         {}, false, 0.0, 120.0, 0},
        {QStringLiteral("B2.2"), QStringLiteral("最高血压"), QStringLiteral("文本"),
         {}, false, 0, 0, 0},
        {QStringLiteral("B2.3"), QStringLiteral("高血压是否规律服药"), QStringLiteral("单选"),
         {{QStringLiteral("1 是"), QStringLiteral("1")},
          {QStringLiteral("2 否"), QStringLiteral("2")}},
         false, 0, 0, 0},
        {QStringLiteral("B2.4"), QStringLiteral("平素血压水平"), QStringLiteral("文本"),
         {}, false, 0, 0, 0},
        {QStringLiteral("B2.5"), QStringLiteral("血压是否稳定"), QStringLiteral("单选"),
         {{QStringLiteral("1 是"), QStringLiteral("1")},
          {QStringLiteral("2 否"), QStringLiteral("2")}},
         false, 0, 0, 0},
        {QStringLiteral("B3"), QStringLiteral("是否有糖尿病病史"), QStringLiteral("单选"),
         {{QStringLiteral("1 是"), QStringLiteral("1")},
          {QStringLiteral("2 否"), QStringLiteral("2")}},
         true, 0, 0, 0},
        {QStringLiteral("B3.1"), QStringLiteral("糖尿病患病年限"), QStringLiteral("数字"),
         {}, false, 0.0, 120.0, 0},
        {QStringLiteral("B3.2"), QStringLiteral("糖尿病是否规律服药"), QStringLiteral("单选"),
         {{QStringLiteral("1 是"), QStringLiteral("1")},
          {QStringLiteral("2 否"), QStringLiteral("2")}},
         false, 0, 0, 0},
        {QStringLiteral("B3.3"), QStringLiteral("血糖是否稳定"), QStringLiteral("单选"),
         {{QStringLiteral("1 是"), QStringLiteral("1")},
          {QStringLiteral("2 否"), QStringLiteral("2")}},
         false, 0, 0, 0},
        {QStringLiteral("B4"), QStringLiteral("是否有冠心病病史"), QStringLiteral("单选"),
         {{QStringLiteral("1 是"), QStringLiteral("1")},
          {QStringLiteral("2 否"), QStringLiteral("2")}},
         true, 0, 0, 0},
        {QStringLiteral("B4.1"), QStringLiteral("冠心病患病年限"), QStringLiteral("数字"),
         {}, false, 0.0, 120.0, 0},
        {QStringLiteral("B4.2"), QStringLiteral("冠心病是否规律服药"), QStringLiteral("单选"),
         {{QStringLiteral("1 是"), QStringLiteral("1")},
          {QStringLiteral("2 否"), QStringLiteral("2")}},
         false, 0, 0, 0},
        {QStringLiteral("B4.3"), QStringLiteral("冠心病病情是否稳定"), QStringLiteral("单选"),
         {{QStringLiteral("1 是"), QStringLiteral("1")},
          {QStringLiteral("2 否"), QStringLiteral("2")}},
         false, 0, 0, 0},
        {QStringLiteral("B4.4"), QStringLiteral("是否心功能不全"), QStringLiteral("单选"),
         {{QStringLiteral("1 是"), QStringLiteral("1")},
          {QStringLiteral("2 否"), QStringLiteral("2")}},
         false, 0, 0, 0},
        {QStringLiteral("B5"), QStringLiteral("是否高脂血症史"), QStringLiteral("单选"),
         {{QStringLiteral("1 是"), QStringLiteral("1")},
          {QStringLiteral("2 否"), QStringLiteral("2")}},
         true, 0, 0, 0},
        {QStringLiteral("B5.1"), QStringLiteral("高脂血症患病年限"), QStringLiteral("数字"),
         {}, false, 0.0, 120.0, 0},
        {QStringLiteral("B5.2"), QStringLiteral("高脂血症是否规律服药"), QStringLiteral("单选"),
         {{QStringLiteral("1 是"), QStringLiteral("1")},
          {QStringLiteral("2 否"), QStringLiteral("2")}},
         false, 0, 0, 0},
        {QStringLiteral("B5.3"), QStringLiteral("高脂血症病情是否稳定"), QStringLiteral("单选"),
         {{QStringLiteral("1 是"), QStringLiteral("1")},
          {QStringLiteral("2 否"), QStringLiteral("2")}},
         false, 0, 0, 0},
        {QStringLiteral("B6"), QStringLiteral("是否贫血病史"), QStringLiteral("单选"),
         {{QStringLiteral("1 是"), QStringLiteral("1")},
          {QStringLiteral("2 否"), QStringLiteral("2")}},
         true, 0, 0, 0},
        {QStringLiteral("B6.1"), QStringLiteral("贫血患病年限"), QStringLiteral("数字"),
         {}, false, 0.0, 120.0, 0},
        {QStringLiteral("B6.2"), QStringLiteral("贫血是否规律服药"), QStringLiteral("单选"),
         {{QStringLiteral("1 是"), QStringLiteral("1")},
          {QStringLiteral("2 否"), QStringLiteral("2")}},
         false, 0, 0, 0},
        {QStringLiteral("B6.3"), QStringLiteral("贫血病情是否稳定"), QStringLiteral("单选"),
         {{QStringLiteral("1 是"), QStringLiteral("1")},
          {QStringLiteral("2 否"), QStringLiteral("2")}},
         false, 0, 0, 0},
        {QStringLiteral("B7"), QStringLiteral("是否CO中毒史"), QStringLiteral("单选"),
         {{QStringLiteral("1 是"), QStringLiteral("1")},
          {QStringLiteral("2 否"), QStringLiteral("2")}},
         true, 0, 0, 0},
        {QStringLiteral("B7.1"), QStringLiteral("CO中毒距今年限"), QStringLiteral("数字"),
         {}, false, 0.0, 120.0, 0},
        {QStringLiteral("B7.2"), QStringLiteral("CO中毒是否致急性认知障碍"), QStringLiteral("单选"),
         {{QStringLiteral("1 是"), QStringLiteral("1")},
          {QStringLiteral("2 否"), QStringLiteral("2")}},
         false, 0, 0, 0},
        {QStringLiteral("B7.3"), QStringLiteral("CO中毒是否加重原有认知障碍"), QStringLiteral("单选"),
         {{QStringLiteral("1 是"), QStringLiteral("1")},
          {QStringLiteral("2 否"), QStringLiteral("2")}},
         false, 0, 0, 0},
        {QStringLiteral("B8"), QStringLiteral("是否手术全身麻醉史"), QStringLiteral("单选"),
         {{QStringLiteral("1 是"), QStringLiteral("1")},
          {QStringLiteral("2 否"), QStringLiteral("2")}},
         true, 0, 0, 0},
        {QStringLiteral("B8.1"), QStringLiteral("全麻距今年限"), QStringLiteral("数字"),
         {}, false, 0.0, 120.0, 0},
        {QStringLiteral("B8.2"), QStringLiteral("全麻是否致急性认知障碍"), QStringLiteral("单选"),
         {{QStringLiteral("1 是"), QStringLiteral("1")},
          {QStringLiteral("2 否"), QStringLiteral("2")}},
         false, 0, 0, 0},
        {QStringLiteral("B8.3"), QStringLiteral("全麻是否加重原有认知障碍"), QStringLiteral("单选"),
         {{QStringLiteral("1 是"), QStringLiteral("1")},
          {QStringLiteral("2 否"), QStringLiteral("2")}},
         false, 0, 0, 0},
        {QStringLiteral("B9"), QStringLiteral("是否甲状腺功能异常史"), QStringLiteral("单选"),
         {{QStringLiteral("1 是"), QStringLiteral("1")},
          {QStringLiteral("2 否"), QStringLiteral("2")}},
         true, 0, 0, 0},
        {QStringLiteral("B9.1"), QStringLiteral("甲状腺异常确诊年限"), QStringLiteral("数字"),
         {}, false, 0.0, 120.0, 0},
        {QStringLiteral("B9.2"), QStringLiteral("甲状腺病是否规律服药"), QStringLiteral("单选"),
         {{QStringLiteral("1 是"), QStringLiteral("1")},
          {QStringLiteral("2 否"), QStringLiteral("2")}},
         false, 0, 0, 0},
        {QStringLiteral("B9.3"), QStringLiteral("该病是否致急性认知障碍"), QStringLiteral("单选"),
         {{QStringLiteral("1 是"), QStringLiteral("1")},
          {QStringLiteral("2 否"), QStringLiteral("2")}},
         false, 0, 0, 0},
        {QStringLiteral("B9.4"), QStringLiteral("该病是否加重原有认知障碍"), QStringLiteral("单选"),
         {{QStringLiteral("1 是"), QStringLiteral("1")},
          {QStringLiteral("2 否"), QStringLiteral("2")}},
         false, 0, 0, 0},
        {QStringLiteral("B10"), QStringLiteral("是否脑外伤史"), QStringLiteral("单选"),
         {{QStringLiteral("1 是"), QStringLiteral("1")},
          {QStringLiteral("2 否"), QStringLiteral("2")}},
         true, 0, 0, 0},
        {QStringLiteral("B10.1"), QStringLiteral("脑外伤距今年限"), QStringLiteral("数字"),
         {}, false, 0.0, 120.0, 0},
        {QStringLiteral("B10.2"), QStringLiteral("脑外伤是否致急性认知障碍"), QStringLiteral("单选"),
         {{QStringLiteral("1 是"), QStringLiteral("1")},
          {QStringLiteral("2 否"), QStringLiteral("2")}},
         false, 0, 0, 0},
        {QStringLiteral("B10.3"), QStringLiteral("脑外伤是否加重原有认知障碍"), QStringLiteral("单选"),
         {{QStringLiteral("1 是"), QStringLiteral("1")},
          {QStringLiteral("2 否"), QStringLiteral("2")}},
         false, 0, 0, 0},
        {QStringLiteral("B11"), QStringLiteral("是否痴呆家族史"), QStringLiteral("单选"),
         {{QStringLiteral("1 是"), QStringLiteral("1")},
          {QStringLiteral("2 否"), QStringLiteral("2")}},
         true, 0, 0, 0},
        {QStringLiteral("B11.1"), QStringLiteral("一级亲属患病人数"), QStringLiteral("数字"),
         {}, false, 0.0, 100.0, 0},
        {QStringLiteral("B11.2"), QStringLiteral("二级亲属患病人数"), QStringLiteral("数字"),
         {}, false, 0.0, 100.0, 0},
        {QStringLiteral("B12"), QStringLiteral("有无MRI禁忌(支架/假牙)"), QStringLiteral("单选"),
         {{QStringLiteral("1 无"), QStringLiteral("1")},
          {QStringLiteral("2 有"), QStringLiteral("2")}},
         true, 0, 0, 0},
        {QStringLiteral("B13"), QStringLiteral("其他既往史补充"), QStringLiteral("文本"),
         {}, false, 0, 0, 0},
        {QStringLiteral("C1"), QStringLiteral("是否吸烟史"), QStringLiteral("单选"),
         {{QStringLiteral("1 是"), QStringLiteral("1")},
          {QStringLiteral("2 否"), QStringLiteral("2")}},
         true, 0, 0, 0},
        {QStringLiteral("C1.1"), QStringLiteral("吸烟年限"), QStringLiteral("数字"),
         {}, false, 0.0, 120.0, 0},
        {QStringLiteral("C1.2"), QStringLiteral("每日吸烟支数"), QStringLiteral("数字"),
         {}, false, 0.0, 100.0, 0},
        {QStringLiteral("C1.3"), QStringLiteral("是否戒烟"), QStringLiteral("单选"),
         {{QStringLiteral("1 是"), QStringLiteral("1")},
          {QStringLiteral("2 否"), QStringLiteral("2")}},
         false, 0, 0, 0},
        {QStringLiteral("C1.4"), QStringLiteral("戒烟年限"), QStringLiteral("数字"),
         {}, false, 0.0, 120.0, 0},
        {QStringLiteral("C2"), QStringLiteral("是否饮酒史"), QStringLiteral("单选"),
         {{QStringLiteral("1 是"), QStringLiteral("1")},
          {QStringLiteral("2 否"), QStringLiteral("2")}},
         true, 0, 0, 0},
        {QStringLiteral("C2.1"), QStringLiteral("每日饮酒量"), QStringLiteral("文本"),
         {}, false, 0, 0, 0},
        {QStringLiteral("C2.2"), QStringLiteral("饮酒年限"), QStringLiteral("数字"),
         {}, false, 0.0, 120.0, 0},
        {QStringLiteral("C2.3"), QStringLiteral("是否戒酒"), QStringLiteral("单选"),
         {{QStringLiteral("1 是"), QStringLiteral("1")},
          {QStringLiteral("2 否"), QStringLiteral("2")}},
         false, 0, 0, 0},
        {QStringLiteral("C2.3.1"), QStringLiteral("戒酒年限"), QStringLiteral("数字"),
         {}, false, 0.0, 120.0, 0},
        {QStringLiteral("C3.1"), QStringLiteral("饮食偏向"), QStringLiteral("单选"),
         {{QStringLiteral("1 素食"), QStringLiteral("1")},
          {QStringLiteral("2 肉食"), QStringLiteral("2")},
          {QStringLiteral("3 普通饮食"), QStringLiteral("3")}},
         true, 0, 0, 0},
        {QStringLiteral("C3.2"), QStringLiteral("平时是否饮酒"), QStringLiteral("单选"),
         {{QStringLiteral("1 是"), QStringLiteral("1")},
          {QStringLiteral("2 否"), QStringLiteral("2")}},
         true, 0, 0, 0},
        {QStringLiteral("C3.2.1"), QStringLiteral("饮酒频率"), QStringLiteral("单选"),
         {{QStringLiteral("1 每天"), QStringLiteral("1")},
          {QStringLiteral("2 每周多次"), QStringLiteral("2")},
          {QStringLiteral("3 每周一次"), QStringLiteral("3")},
          {QStringLiteral("4 很少"), QStringLiteral("4")},
          {QStringLiteral("5 从不"), QStringLiteral("5")}},
         false, 0, 0, 0},
        {QStringLiteral("C3.3"), QStringLiteral("平时是否喝茶"), QStringLiteral("单选"),
         {{QStringLiteral("1 是"), QStringLiteral("1")},
          {QStringLiteral("2 否"), QStringLiteral("2")}},
         true, 0, 0, 0},
        {QStringLiteral("C3.3.1"), QStringLiteral("喝茶频率"), QStringLiteral("单选"),
         {{QStringLiteral("1 每天"), QStringLiteral("1")},
          {QStringLiteral("2 每周多次"), QStringLiteral("2")},
          {QStringLiteral("3 每周一次"), QStringLiteral("3")},
          {QStringLiteral("4 很少"), QStringLiteral("4")},
          {QStringLiteral("5 从不"), QStringLiteral("5")}},
         false, 0, 0, 0},
        {QStringLiteral("C3.4"), QStringLiteral("平时是否喝咖啡"), QStringLiteral("单选"),
         {{QStringLiteral("1 是"), QStringLiteral("1")},
          {QStringLiteral("2 否"), QStringLiteral("2")}},
         true, 0, 0, 0},
        {QStringLiteral("C3.4.1"), QStringLiteral("喝咖啡频率"), QStringLiteral("单选"),
         {{QStringLiteral("1 每天"), QStringLiteral("1")},
          {QStringLiteral("2 每周多次"), QStringLiteral("2")},
          {QStringLiteral("3 每周一次"), QStringLiteral("3")},
          {QStringLiteral("4 很少"), QStringLiteral("4")},
          {QStringLiteral("5 从不"), QStringLiteral("5")}},
         false, 0, 0, 0},
        {QStringLiteral("C3.5"), QStringLiteral("平时是否吃鱼"), QStringLiteral("单选"),
         {{QStringLiteral("1 是"), QStringLiteral("1")},
          {QStringLiteral("2 否"), QStringLiteral("2")}},
         true, 0, 0, 0},
        {QStringLiteral("C3.5.1"), QStringLiteral("吃鱼频率"), QStringLiteral("单选"),
         {{QStringLiteral("1 每天"), QStringLiteral("1")},
          {QStringLiteral("2 每周多次"), QStringLiteral("2")},
          {QStringLiteral("3 每周一次"), QStringLiteral("3")},
          {QStringLiteral("4 很少"), QStringLiteral("4")},
          {QStringLiteral("5 从不"), QStringLiteral("5")}},
         false, 0, 0, 0},
        {QStringLiteral("D01"), QStringLiteral("[SCD-Q9]你认为自己有记忆问题吗"), QStringLiteral("单选"),
         {{QStringLiteral("1 是"), QStringLiteral("1")},
          {QStringLiteral("2 否"), QStringLiteral("2")}},
         true, 0, 0, 0},
        {QStringLiteral("D02"), QStringLiteral("[SCD-Q9]回忆3-5天前对话有困难吗"), QStringLiteral("单选"),
         {{QStringLiteral("1 是"), QStringLiteral("1")},
          {QStringLiteral("2 否"), QStringLiteral("2")}},
         true, 0, 0, 0},
        {QStringLiteral("D03"), QStringLiteral("[SCD-Q9]近两年觉得自己存在记忆问题吗"), QStringLiteral("单选"),
         {{QStringLiteral("1 是"), QStringLiteral("1")},
          {QStringLiteral("2 否"), QStringLiteral("2")}},
         true, 0, 0, 0},
        {QStringLiteral("D04"), QStringLiteral("[SCD-Q9]忘记重要日期发生频率"), QStringLiteral("单选"),
         {{QStringLiteral("1 经常"), QStringLiteral("1")},
          {QStringLiteral("2 偶尔"), QStringLiteral("2")},
          {QStringLiteral("3 从未"), QStringLiteral("3")}},
         true, 0, 0, 0},
        {QStringLiteral("D05"), QStringLiteral("[SCD-Q9]忘记常用号码发生频率"), QStringLiteral("单选"),
         {{QStringLiteral("1 经常"), QStringLiteral("1")},
          {QStringLiteral("2 偶尔"), QStringLiteral("2")},
          {QStringLiteral("3 从未"), QStringLiteral("3")}},
         true, 0, 0, 0},
        {QStringLiteral("D06"), QStringLiteral("[SCD-Q9]容易忘记要做要说的事情吗"), QStringLiteral("单选"),
         {{QStringLiteral("1 是"), QStringLiteral("1")},
          {QStringLiteral("2 否"), QStringLiteral("2")}},
         true, 0, 0, 0},
        {QStringLiteral("D07"), QStringLiteral("[SCD-Q9]到商店忘记想买物品频率"), QStringLiteral("单选"),
         {{QStringLiteral("1 经常"), QStringLiteral("1")},
          {QStringLiteral("2 偶尔"), QStringLiteral("2")},
          {QStringLiteral("3 从未"), QStringLiteral("3")}},
         true, 0, 0, 0},
        {QStringLiteral("D08"), QStringLiteral("[SCD-Q9]记忆力比5年前差吗"), QStringLiteral("单选"),
         {{QStringLiteral("1 是"), QStringLiteral("1")},
          {QStringLiteral("2 否"), QStringLiteral("2")}},
         true, 0, 0, 0},
        {QStringLiteral("D09"), QStringLiteral("[SCD-Q9]越来越记不住东西放哪吗"), QStringLiteral("单选"),
         {{QStringLiteral("1 是"), QStringLiteral("1")},
          {QStringLiteral("2 否"), QStringLiteral("2")}},
         true, 0, 0, 0},
        {QStringLiteral("D_SCORE"), QStringLiteral("SCD-Q9总分"), QStringLiteral("数字"),
         {}, false, 0.0, 9.0, 1},
        {QStringLiteral("F9.1"), QStringLiteral("HAMD忧郁情绪"), QStringLiteral("数字"),
         {}, true, 0.0, 4.0, 0},
        {QStringLiteral("F9.2"), QStringLiteral("HAMD有罪感"), QStringLiteral("数字"),
         {}, true, 0.0, 4.0, 0},
        {QStringLiteral("F9.3"), QStringLiteral("HAMD自杀"), QStringLiteral("数字"),
         {}, true, 0.0, 4.0, 0},
        {QStringLiteral("F9.4"), QStringLiteral("HAMD入睡困难"), QStringLiteral("数字"),
         {}, true, 0.0, 2.0, 0},
        {QStringLiteral("F9.5"), QStringLiteral("HAMD睡眠不深"), QStringLiteral("数字"),
         {}, true, 0.0, 2.0, 0},
        {QStringLiteral("F9.6"), QStringLiteral("HAMD早醒"), QStringLiteral("数字"),
         {}, true, 0.0, 2.0, 0},
        {QStringLiteral("F9.7"), QStringLiteral("HAMD工作和兴趣"), QStringLiteral("数字"),
         {}, true, 0.0, 4.0, 0},
        {QStringLiteral("F9.8"), QStringLiteral("HAMD阻滞(缓慢)"), QStringLiteral("数字"),
         {}, true, 0.0, 4.0, 0},
        {QStringLiteral("F9.9"), QStringLiteral("HAMD激越"), QStringLiteral("数字"),
         {}, true, 0.0, 4.0, 0},
        {QStringLiteral("F9.10"), QStringLiteral("HAMD精神性焦虑"), QStringLiteral("数字"),
         {}, true, 0.0, 4.0, 0},
        {QStringLiteral("F9.11"), QStringLiteral("HAMD躯体性焦虑"), QStringLiteral("数字"),
         {}, true, 0.0, 4.0, 0},
        {QStringLiteral("F9.12"), QStringLiteral("HAMD胃肠道症状"), QStringLiteral("数字"),
         {}, true, 0.0, 2.0, 0},
        {QStringLiteral("F9.13"), QStringLiteral("HAMD全身症状"), QStringLiteral("数字"),
         {}, true, 0.0, 2.0, 0},
        {QStringLiteral("F9.14"), QStringLiteral("HAMD性症状"), QStringLiteral("数字"),
         {}, true, 0.0, 2.0, 0},
        {QStringLiteral("F9.15"), QStringLiteral("HAMD疑病"), QStringLiteral("数字"),
         {}, true, 0.0, 4.0, 0},
        {QStringLiteral("F9.16"), QStringLiteral("HAMD体重减轻"), QStringLiteral("数字"),
         {}, true, 0.0, 2.0, 0},
        {QStringLiteral("F9.17"), QStringLiteral("HAMD自知力"), QStringLiteral("数字"),
         {}, true, 0.0, 2.0, 0},
        {QStringLiteral("F9_SCORE"), QStringLiteral("HAMD抑郁量表总分"), QStringLiteral("数字"),
         {}, false, 0.0, 52.0, 0},
        {QStringLiteral("J01"), QStringLiteral("最终诊断分类"), QStringLiteral("单选"),
         {{QStringLiteral("1 SCD"), QStringLiteral("1")},
          {QStringLiteral("2 aMCI"), QStringLiteral("2")},
          {QStringLiteral("3 AD"), QStringLiteral("3")},
          {QStringLiteral("4 NC"), QStringLiteral("4")},
          {QStringLiteral("5 svMCI"), QStringLiteral("5")},
          {QStringLiteral("6 FTD"), QStringLiteral("6")},
          {QStringLiteral("7 Depression"), QStringLiteral("7")},
          {QStringLiteral("8 FAD"), QStringLiteral("8")},
          {QStringLiteral("9 DLB"), QStringLiteral("9")}},
         true, 0, 0, 0},
        {QStringLiteral("K01"), QStringLiteral("预计随访时间"), QStringLiteral("日期"),
         {}, false, 0, 0, 0},
        {QStringLiteral("SIGN"), QStringLiteral("做量表者签字"), QStringLiteral("文本"),
         {}, false, 0, 0, 0}
    };

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(24, 24, 24, 24);
    layout->setSpacing(16);

    auto* heading = new QLabel(QStringLiteral("量表填写"), this);
    QFont titleFont = heading->font();
    titleFont.setPointSize(18);
    titleFont.setBold(true);
    heading->setFont(titleFont);
    layout->addWidget(heading);

    auto* description = new QLabel(
        QStringLiteral("选择患者和量表，记录本次评估的答案。"), this);
    description->setWordWrap(true);
    layout->addWidget(description);

    auto* form = new QFormLayout();
        for (const QuestionDef& q : defs_) {
        QWidget* widget = nullptr;
        if (q.type == QStringLiteral("数字")) {
            auto* spin = new QDoubleSpinBox(this);
            spin->setRange(-1.0, q.max);
            spin->setDecimals(q.decimals);
            spin->setValue(-1.0);
            spin->setSpecialValueText(QStringLiteral("未答"));
            widget = spin;
        } else if (q.type == QStringLiteral("单选")) {
            auto* combo = new QComboBox(this);
            combo->addItem(QStringLiteral("请选择"), QString());
            for (const auto& item : q.options) {
                combo->addItem(item.first, item.second);
            }
            widget = combo;
        } else if (q.type == QStringLiteral("文本")) {
            widget = new QLineEdit(this);
        } else if (q.type == QStringLiteral("日期")) {
            auto* date = new QDateEdit(this);
            date->setCalendarPopup(true);
            date->setDisplayFormat(QStringLiteral("yyyy-MM-dd"));
            widget = date;
        }
        widgets_.append(widget);
        form->addRow(q.text + (q.required ? QStringLiteral(" *") : QString()), widget);
    }
    auto* formWidget = new QWidget(this);
    formWidget->setLayout(form);

    auto* scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setWidget(formWidget);
    layout->addWidget(scroll, 1);

    auto* previewBtn = new QPushButton(QStringLiteral("查看答案格式（测试）"), this);
    layout->addWidget(previewBtn);

    connect(previewBtn, &QPushButton::clicked, this, [this]() {
        const QString json = QString::fromUtf8(
            QJsonDocument(collectAnswers()).toJson(QJsonDocument::Indented));
        QMessageBox::information(this, QStringLiteral("answers 预览"), json);
    });

    auto* draftBtn = new QPushButton(QStringLiteral("暂存草稿"), this);
    layout->addWidget(draftBtn);
    connect(draftBtn, &QPushButton::clicked, this, [this]() {
        saveCurrentAssessment(AdScale::SaveMode::Draft);
    });

    auto* submitBtn = new QPushButton(QStringLiteral("正式提交"), this);
    layout->addWidget(submitBtn);
    connect(submitBtn, &QPushButton::clicked, this, [this]() {
        saveCurrentAssessment(AdScale::SaveMode::Submit);
    });

    auto* empty = new QLabel(QStringLiteral("尚未选择患者"), this);
    empty->setAlignment(Qt::AlignCenter);
    layout->addWidget(empty);
    auto* help = new QLabel(QStringLiteral("患者档案建立后，可在此开始一次量表评估。"), this);
    help->setWordWrap(true);
    help->setAlignment(Qt::AlignCenter);
    layout->addWidget(help);
    layout->addStretch();
}

bool AssessmentPage::saveCurrentAssessment(AdScale::SaveMode mode)
{
    const QJsonObject answers = collectAnswers();

    // 正式提交才强制查必填；暂存草稿允许留空。
    if (mode == AdScale::SaveMode::Submit) {
        QStringList missing;
        for (const QuestionDef& q : defs_) {
            if (q.required && answers.value(q.no).isNull()) {
                missing << QStringLiteral("%1 %2").arg(q.no, q.text);
            }
        }
        if (!missing.isEmpty()) {
            QMessageBox::warning(this, QStringLiteral("漏填必填项"),
                QStringLiteral("以下必填项未填写，无法提交：\n\n%1")
                    .arg(missing.join(QStringLiteral("\n"))));
            return false;
        }
    }

    // 主窗口还没把存储接口传进来时，给出提示。
    if (!service_) {
        QMessageBox::information(this, QStringLiteral("待接入存储"),
            QStringLiteral("页面答案已整理好，等待主窗口接入数据存储接口。"));
        return false;
    }

    AdScale::AssessmentInput input;
    input.assessmentId   = currentAssessmentId_;
    input.patientId      = QStringLiteral("TODO_当前患者ID");
    input.hospitalId     = QStringLiteral("TODO_当前医院ID");
    input.scaleCode      = QStringLiteral("TODO_量表编码");
    input.scaleVersion   = QStringLiteral("TODO_字段版本");
    input.assessmentDate = QDate::currentDate();
    input.answers        = answers;

    const AdScale::Result<AdScale::Assessment> result =
        service_->saveAssessment(input, mode);

    if (!result.ok()) {
        QStringList lines;
        for (const AdScale::FieldError& e : result.fieldErrors) {
            lines << QStringLiteral("%1：%2").arg(e.field, e.message);
        }
        QMessageBox::warning(this, QStringLiteral("保存失败"),
            result.message + (lines.isEmpty() ? QString()
                : QStringLiteral("\n\n%1").arg(lines.join(QStringLiteral("\n")))));
        return false;
    }

    // 首次保存成功后记下编号，继续保存时带回，避免重复新建。
    if (result.data) {
        currentAssessmentId_ = result.data->assessmentId;
    }

    QMessageBox::information(this, QStringLiteral("保存成功"),
        mode == AdScale::SaveMode::Draft
            ? QStringLiteral("草稿已保存。")
            : QStringLiteral("量表已正式提交。"));
    return true;
}

QJsonObject AssessmentPage::collectAnswers() const
{
    QJsonObject answers;
    for (const QuestionDef& q : defs_) {
        answers.insert(q.no, QJsonValue::Null);
    }
    for (int i = 0; i < defs_.size(); ++i) {
        const QuestionDef& q = defs_.at(i);
        QWidget* w = widgets_.at(i);
        if (q.type == QStringLiteral("数字")) {
            const double v = qobject_cast<QDoubleSpinBox*>(w)->value();
            if (v >= 0.0) {
                if (q.decimals > 0) {
                    answers.insert(q.no, v);                 // 小数题保留小数
                } else {
                    answers.insert(q.no, static_cast<int>(v)); // 0 是有效答案
                }
            }
        }else if (q.type == QStringLiteral("单选")) {
            auto* combo = qobject_cast<QComboBox*>(w);
            if (combo->currentIndex() > 0) {
                answers.insert(q.no, combo->currentData().toString());
            }
        } else if (q.type == QStringLiteral("文本")) {
            const QString t = qobject_cast<QLineEdit*>(w)->text().trimmed();
            if (!t.isEmpty()) { answers.insert(q.no, t); }
        } else if (q.type == QStringLiteral("日期")) {
            const QDate d = qobject_cast<QDateEdit*>(w)->date();
            if (d.isValid()) { answers.insert(q.no, d.toString(QStringLiteral("yyyy-MM-dd"))); }
        }
    }
    return answers;
}
