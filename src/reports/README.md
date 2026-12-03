# 统计导出模块

C（吴虹霖）的 `AdScale::ReportService` 实现了 `IReportService`，通过 B 提供的 `IRecordService` 查询记录。

查询页面位于 `src/pages/searchpage.cpp`。列表、统计和导出使用同一个 `AssessmentFilter`。

- `exportData()` 生成 v1.0 JSON 数据包，用于导入和跨院合并，包含评估记录、关联患者、登记医院和评估医院。
- `exportExcel()` 生成 Excel 报表。“查询明细”每行是一份评估，答案列用“量表编号 / 版本 / 题号”标识。“统计汇总”包含患者数、记录数、草稿数、已提交数及各量表的记录数。数值答案保持为数字，空答案留空，选项编码按文本保存。

CMake 从 QXlsx 上游获取固定版本。开启 `AD_SCALE_BUILD_TESTS` 后，`ctest` 的 `excel-export` 用例会验证筛选结果、答案类型、空结果、写入失败和 JSON 数据包兼容性。
