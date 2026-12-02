# 统计导出模块

C（吴虹霖）的 `AdScale::ReportService` 实现了 `IReportService`，通过 B 提供的 `IRecordService` 查询记录。

查询页面位于 `src/pages/searchpage.cpp`。列表、统计和导出使用同一个 `AssessmentFilter`。导出按 v1.0 约定携带评估记录、关联患者、登记医院和评估医院。
