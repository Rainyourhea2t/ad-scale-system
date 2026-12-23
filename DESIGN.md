# 录入工作站设计与影响分析

基线 c618a99。主窗口三个页签，PatientPage 建档与修改 → createEntry 按医院、患者和量表筛选历史 → editForm 新建、续填、只读或更正 → RecordService 保存 → SearchPage 查询及 ReportService 报表。演示模式仍使用原 AssessmentPage。正式表来自 21 份 JSON 与 unified/rules.json，经 entryFields 合并原题和纸表补录。草稿留本地，提交经统一校验与 writer 同事务映射，缺少公共核心项时可能只有本地记录。脱敏结果、含档案的 JSON 与 Excel 不是同一导出范围。

## 现状与取舍
850×660 弹窗里日期独占整行，题干被输入框挤窄，查找结果覆盖进度，关闭无保护。量表下拉看不到其他量表记录，单一计数混合必填和补录。MMSE 等题目按实际字典显示，示意图不能替代题库。

参考 https://github.com/aehrc/smart-forms/tree/e8fd832 的 assets/generic-form.png、FormBodyTabList、ItemFieldGrid 和 AccessibleFeedback。借鉴按标识组织分组、标签与控件分列、反馈优先于说明。采用 Qt 原生焦点和本地事务，保留纸表顺序及特殊状态。Apache-2.0，未引入其代码或素材。

## 原型
src/pages/entry.cpp 与同目录样式辅助文件负责录入。深海蓝横栏，白色工作纸，浅灰分隔，青色仅强调选中与主要操作。微软雅黑 14px，标题 20px，间距 8/16/24px，控件圆角 4px。左侧按用途分组，显示同院同患者最近记录状态。中间按原顺序分段，保留题号和搜索。右侧可收起，区分已录、必填和手录总分。底部固定保存与提交。避免将已填写当作已通过校验。切换量表需防止丢失修改。测试关注条件项、特殊值、长文、只读、更正版本及跨患者误写。测试文件 tests/record_report_integration_test.cpp 验证实际窗口。

## 确认后
mainwindow.cpp 统一顶部导航，patientpage.* 增加姓名和编号检索、医院筛选、评估次数及直接进入评估。entry.cpp 历史区与 searchpage.* 统一日期、医院、量表和状态列，仅对同人同版本同分数字段展示纵向变化。查询保留筛选变更后禁用导出，明确区分三类导出。统一空态、加载、长错误和可滚动详情。核对 ABC 接口、修订冲突、导入回滚、重启回显、公共表检查及导出逐项一致性。上述推广待确认。
