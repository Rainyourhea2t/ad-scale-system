# 数据存储模块

B（徐小杰）在本目录实现 `AdScale::IRecordService`。公共声明位于 `src/shared/service_contract.h`，实现类为 `RecordService`。

页面通过该公共接口读写数据。普通启动的数据库位于本机 `AD_SCALE_DATA_DIR` 指定的目录，未设置时使用系统应用数据目录。临床演示与临时体验显式指定独立路径，见[启动说明](../../README.md)。Git 只管理代码、建表脚本、字段规则和虚构测试数据，不提交实际数据库。

已实现医院名单、患者保存和查询、量表记录读取和查询，以及 21 种量表 1.0 的草稿保存和正式提交，包括 MOCAB、SCD、HAMD17、HAMA、MMSE、FAQ、NPI、CDR 等。完整清单、字段来源和条件题规则见 [多量表字段与接入](../../docs/多量表字段与接入.md)。已支持 schemaVersion=1 的 JSON 完整数据包导入与合并；导入与保存使用相同规则，重复对象跳过，冲突整包拒绝，失败事务回滚。操作及格式见 [数据导入与合并](../../docs/数据导入与合并.md)。

普通启动已将真实数据服务接入查询页和统计导出模块。患者档案与量表录入已接入。任务保存在 `Workflow` 的任务明细中，完成本表不等于正式发布。跨模块测试使用独立临时数据库，覆盖查询页面、统计、JSON／Excel 导出和独立进程重启。

## 第一张量表：MOCAB 1.0

字段来源为小组附件 `MOCA.xlsx` 的 `MOCA (2)` 工作表 `A2:H24`。规则存放在 `scales/mocab-1.0.json`，共 23 个字段，其中 22 个为提交必填项，`S01` 总分为选填。JSON 保留原题号和来源行，便于与附件核对。`1.0` 是本项目的电子字段版本，不代表医学量表版本。

- `scaleCode` 固定为 `MOCAB`，`scaleVersion` 为 `1.0`。
- 程序题号将表格中的不换行连字符 `‑` 统一为 ASCII `-`，例如原题号 `3‑2` 对应 `answers["3-2"]`。其他题号不变，不能混用两个字符。
- 分项得分采用 JSON 数字，不接受数字字符串、布尔值或超范围值。各分项为离散整数分值。
- `T01` 和 `T02` 为 `HH:mm` 时间字符串，例如 `09:05`。两者填写后，结束时间必须不早于开始时间，依据附件不支持跨午夜。
- `S01` 只检查数字类型及 0～30 范围。来源未明确要求总分整数，因此不额外施加整数约束。总分不自动计算，也不检查是否等于分项之和。
- 草稿允许缺题和缺评估日期，已有答案仍需合法。保存后补齐所有题号，未答为 JSON `null`，有效的 `0` 保持为 `0`。
- 正式提交需要评估日期和全部 22 个必填答案。评估日期不能晚于今天。校验失败返回 `fieldErrors`，答案路径例如 `answers.3-2`。
- 本表没有 NA 选项，`"NA"` 不能代替数字。FAQ、ECOG 条目允许独立字符串标记 `"NA"`，不会转换为 0 或 null。
- 每次保存传入完整的当前答案对象，不是局部补丁；更新时省略的题号会被保存为未答。

## 调用与保存行为

先调用 `initializeDatabase()`，再创建 `AdScale::RecordService`。第一次保存时 `assessmentId` 为空。保存成功后，页面必须保留返回的 `assessmentId`，再次保存时传回该编号，否则会新建另一份记录。

```cpp
AdScale::AssessmentInput input;
input.patientId = existingPatientId; // 已存在的患者编号
input.hospitalId = selectedHospitalId; // 已存在的评估医院
input.scaleCode = QStringLiteral("MOCAB");
input.scaleVersion = QStringLiteral("1.0");
input.answers.insert(QStringLiteral("1"), 0);

auto result = service.saveAssessment(input, AdScale::SaveMode::Draft);
if (result.ok()) {
    input.assessmentId = result.data->assessmentId;
    input.answers = result.data->answers;
}
```

修改保留记录编号和创建时间，更新修改时间。已有记录不能更换患者、量表代码或字段版本。评估医院可与首次登记医院不同。已提交记录不能退回草稿，归档结果须经授权更正。启用账号权限时，非管理员不能通过此接口直接提交，应在评估任务中送审。答案先通过字段校验，随后在同一事务中检查已有记录及患者、医院引用并写入，失败不保留部分修改。

普通录入的草稿和正式提交都由 `saveAssessment()` 执行，通过 `SaveMode` 区分。未实现的量表代码或版本返回 `UnsupportedVersion`，不会写入无校验的数据。

## 验证

测试分别覆盖患者存储、量表查询、MOCAB 保存和校验。测试使用独立临时数据库。部分集成测试在 Windows 下可能留下测试目录，详见[项目核查](../../docs/acceptance/项目核查.md)。构建时启用 `AD_SCALE_BUILD_TESTS=ON`，然后运行 CTest。下面以已配置 Qt 的 `local-debug` 预设为例，运行测试时仍需让 Qt 和编译器运行库在 PATH 中：

```powershell
cmake --preset local-debug -B build/storage-tests -DAD_SCALE_BUILD_TESTS=ON
cmake --build build/storage-tests
ctest --test-dir build/storage-tests --output-on-failure
```
