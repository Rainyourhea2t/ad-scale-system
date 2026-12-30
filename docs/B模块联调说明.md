# B 模块与页面联调

> **历史资料**　下文保留当时的设计、分支和联调状态。现行版本已接入 21 套量表及角色权限，A9 使用数字字符串，正式记录不可直接退回草稿。当前流程见[操作手册](manual.md)，保存约束见[存储说明](../src/storage/README.md)，验收边界见[项目核查](acceptance/项目核查.md)。

本轮以已合并 MoCA-B 功能的 main 为基础。普通启动创建真实的 `AdScale::RecordService`，由 `MainWindow` 传给 C 的查询页和 `ReportService`。`--demo` 仍使用虚构演示服务，不读写业务数据库。

## 已验证和待接入

- 已验证：B 接口建立患者、MoCA-B 草稿保存、正式提交、独立进程重启读取，再由 C 的查询页筛选和展示详情、统计、导出 JSON／Excel。
- 患者建档和量表填写部分通过接口测试，不代表 A 的录入页面已经接入。
- 2026-12-15 核对：A 的患者表单和 SCD 字段表单已通过 PR #7 合并到 main（20731bb），本功能分支已同步这些页面。它们仍未调用 `savePatient()` / `saveAssessment()`，点击量表提交目前只检查必填项。同步保留 A 页面代码，实际保存接入仍由 A 完成。
- A 还需要接入患者保存，增加患者和评估医院选择、MoCA-B 表单、草稿加载和错误展示。
- JSON 导入合并已完成，详见 [数据导入与合并](数据导入与合并.md)。B 新增 20 种量表规则，共支持 21 种代码，详见 [多量表字段与接入](多量表字段与接入.md)；其他输入页面仍待 A 接入，联网同步仍未实现。

## A 接入时使用同一个服务

`main.cpp` 中的 `records` 在窗口关闭后才销毁。页面接收非拥有的 `AdScale::IRecordService*`，不要自行初始化第二份数据库或创建另一个演示服务。接口暂时在界面线程中同步调用。

建议给 `PatientPage`、`AssessmentPage` 增加服务参数，并由 `MainWindow` 像查询页一样传入；此构造函数改动由 A 完成。本轮没有改动 A 的构造函数。

### 患者页

1. 用 `listHospitals()` 填充医院下拉框，显示名称，选项数据保存 `hospitalId`。不要硬编码 `H001`；当前可手动初始化的演示医院编号是 `DEMO-H001` 和 `DEMO-H002`。
2. 组装 `PatientInput` 调用 `savePatient()`。首次保存 `patientId` 为空，成功后保留返回的 `patientId`，修改时再传回。
3. 未知性别使用 `Sex::Unknown`，未知出生日期使用无效 `QDate()`，不要把日期控件的默认日期自动当作已填写答案。患者接口没有草稿／正式提交两种状态，可使用“保存患者”。
4. 成功后调用 `findPatients()` 刷新患者列表，并通知量表页刷新患者选项；失败时保持表单内容，展示 `message` 和 `fieldErrors`。

### MoCA-B 页面

- 固定使用 `scaleCode="MOCAB"`、`scaleVersion="1.0"`。这里的版本是项目字段版本。
- 使用 `src/storage/scales/mocab-1.0.json` 的 23 个字段；题号和类型必须一致。A 的 SCD 表单中的 `A2`、`B1` 等题号不能直接作为 MoCA-B 的答案保存。
- 评估医院可与患者登记医院不同。患者与医院都必须先存在。
- 草稿调用 `saveAssessment(input, SaveMode::Draft)`；提交调用 `SaveMode::Submit`。草稿允许缺题和缺日期，但已填写答案仍须合法。
- 未答是 JSON `null`，合法得分 `0` 是数字。不要把数字转成字符串，不要默认给未答题填 0。
- 时间字段 `T01`／`T02` 使用 `HH:mm` 字符串。总分 `S01` 手动填写且可留空，不自动计算。
- 成功后保存返回的 `assessmentId` 和规范化 `answers`；再次保存传同一个编号，避免多出记录。每次传入完整答案，不是部分字段的补丁。
- 通过 `findAssessments()` 列出历史记录，用 `getAssessment(id)` 回填；已有记录不能更换患者、量表代码或版本。
- `fieldErrors` 中 `answers.3-2` 表示具体题号，可定位控件。校验失败不清空表单，也不把记录标为保存成功。
- 保存成功后再次进入“查询统计”标签会自动刷新。患者页、量表页的数据刷新由 A 接入。

示例（患者和医院须已存在）：

```cpp
AdScale::AssessmentInput input;
input.patientId = selectedPatientId;
input.hospitalId = selectedHospitalId;
input.scaleCode = QStringLiteral("MOCAB");
input.scaleVersion = QStringLiteral("1.0");
input.answers.insert(QStringLiteral("1"), 0);
const auto result = records->saveAssessment(input, AdScale::SaveMode::Draft);
if (result.ok() && result.data) {
    input.assessmentId = result.data->assessmentId;
    input.answers = result.data->answers;
} else {
    // 页面展示 result.message 和 result.fieldErrors，保留用户填写内容。
}
```

## 联调测试

启用 `AD_SCALE_BUILD_TESTS=ON` 后构建并运行 CTest。新增 `record-report-integration` 使用 Qt 离屏平台、临时数据库和虚构患者，并启动独立子进程验证持久化。它覆盖实际查询页的筛选、详情及失败后清空结果，核对真实存储数据与统计、JSON、Excel 的一致性；不会写入用户设置的业务数据库。

Windows 上建议使用纯英文构建目录。此次 Qt 的 moc 在含中文的构建路径中生成 QXlsx 文件失败，切换纯英文构建目录后通过。构建目录由每位成员本机设置，不写入共享配置。

页面接入后的人工验收：新建虚构患者 → 保存未填完的 MoCA-B 草稿 → 关闭程序重开 → 加载草稿补齐并提交 → 查询对应患者与状态 → 查看详情和导出。该点击流程应在 A 完成页面后共同验收。

## 下一步先联调 SCD

A 已有 SCD 表单，优先走通它，再扩展其他输入页面。B 的 `scaleCode="SCD"` / `scaleVersion="1.0"` 字典共 126 个字段，详细差异见 [多量表字段与接入](多量表字段与接入.md)。

1. A 将同一个 IRecordService 注入患者页和量表页。患者保存成功后保留 patientId，并可在量表页选择该患者和实际评估医院。
2. 保存部分 SCD 答案为 Draft，界面记录返回的 assessmentId 和规范化 answers。再次保存必须更新同一条记录。
3. 关闭程序再打开，通过 getAssessment() 重新载入草稿；核对 0 分、null、单选字符串和多选数组原样保留。
4. 补齐 SCD 字典中的适用必填字段，Submit 成功后切换查询统计页，看到对应记录及 Submitted 状态。
5. 将一个病史父题由“是”改为“否”，保存后子题为 null；填写非法选项或漏填必填题时提示具体字段，数据库保持原记录。
6. 导出该患者记录为 JSON，在独立测试数据库中导入，核对内容；重复导入不新增。

这份清单用于 A、B 共同验收。后端及查询页自动化测试通过不等于以上输入页面流程已经通过。
