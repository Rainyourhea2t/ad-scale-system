# 统计导出模块

C（吴虹霖）的 `AdScale::ReportService` 实现了 `IReportService`，通过 B 提供的 `IRecordService` 查询记录。

查询页面位于 `src/pages/searchpage.cpp`。列表、统计和导出使用同一个 `AssessmentFilter`。

- `exportData()` 生成 v1.0 JSON 数据包，用于导入和跨院合并，包含评估记录、关联患者、登记医院和评估医院。
- `exportExcel()` 生成 Excel 报表。“查询明细”每行是一份评估，答案列用“量表编号 / 版本 / 题号”标识。“统计汇总”包含患者数、记录数、草稿数、已提交数及各量表的记录数。数值答案保持为数字，空答案留空，选项编码按文本保存。

CMake 从 QXlsx 上游获取固定版本。开启 `AD_SCALE_BUILD_TESTS` 后，`ctest` 的 `excel-export` 用例会验证筛选结果、答案类型、空结果、写入失败和 JSON 数据包兼容性。

## 导出范围

启用账号权限时，“查询与统计”由管理员访问。修改筛选条件后应重新查询。原始交换 JSON 和 Excel 可能包含身份信息，仅用于受控位置。只有“导出 JSON…”生成的完整交换包用于[跨院导入](../../docs/数据导入与合并.md)。

“导出脱敏结果…”提供公共 SQLite 或结果 JSON。SQLite 仅导出符合筛选、有有效公共映射的正式记录，需核对跳过提示。科研员在“数据探索”按授权导出 CSV。以上文件均不能用于整库恢复。完整备份请使用“备份与恢复”。
