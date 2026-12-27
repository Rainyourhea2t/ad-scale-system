# 第二阶段验收记录 · 2026-12-23

> 本文记录当时版本的验收结果。当前覆盖范围与待验证事项见[项目核查](项目核查.md)。

独立分支 feature/ad-clinical-platform，从 18dd1f5 继续开发。代码提交 468c013。未合并 main。Windows x64、Qt 6.12.0、MinGW 13.1、C++17、Qt SQLite、Qt PrintSupport 与 QXlsx 1.5.1.1。

## 运行与复现

解压 AD-Phase2-Windows-x64.zip 后运行“启动演示.cmd”，相当于 ad-scale-system.exe --clinic-demo。无参数启动会打开并迁移默认业务库。演示库独立保存在 %LOCALAPPDATA%\SoftwareEngineeringGroup\AdScaleSystem\clinic-demo-v2。第一阶段的 clinic-demo-v1 保留。重复启动不再造数据。关闭应用后执行 ad-scale-system.exe --archive-clinic-demo 会把带有效标记的第二阶段演示目录改名为时间戳备份。

[医生工作台](phase-2/医生工作台.png) → [患者档案](phase-2/患者档案.png) → [评估任务](phase-2/评估任务.png) → [审核归档](phase-2/审核归档.png) → [历史评估](phase-2/历史评估.png) → [评估报告](phase-2/评估报告.png) → [趋势分析](phase-2/趋势分析.png) → [随访管理](phase-2/随访管理.png)。另有[草稿管理](phase-2/草稿管理.png)、[量表目录](phase-2/量表目录.png)与[查询统计](phase-2/查询与统计.png)。

1. 双击工作台的待审核任务，在审核页右上角选择“审核医生 · 本地演示”，查看表单并填写意见。退回只开放指定表，评估员需写修改原因再提交。通过后重新切换审核身份确认归档。待审与待归档合并为工作台一个指标，列表按状态区分。
2. 归档后查看报告或申请授权更正。更正期间原有效版继续可用，重新归档后原版保留于历史。旧库已提交记录标明审核信息未知。综合报告只使用同任务同归档版的数据。
3. 随访支持预约、改期、取消及确认到诊。到诊沿用来源患者及量表组合创建新的访视任务。近期随访含逾期及未来七天。趋势按访视顺序等距绘制，分数缺失时断线，版本或评分条件不同、未知时不计算差值。只呈现已有数字评分项及已确认的 ESS 合计，不补造维度或诊断。

## 实测

本机使用独立英文构建目录 D:/ad-phase2-18dd1f5，复制项目 src、tests、sample-data、CMakeLists.txt 和各 CMake 预设，沿用第一阶段缓存的 QXlsx。构建命令如下。

~~~powershell
cmake --preset local-debug -DAD_SCALE_BUILD_TESTS=ON -DFETCHCONTENT_SOURCE_DIR_QXLSX=D:/ad-audit-29dbe7d/qxlsx
cmake --build --preset local-debug -j 4
ctest --test-dir build/local-debug --output-on-failure
~~~

[12/12 项 CTest 通过，16.81 秒](phase-2/result.log)。临床流程测试覆盖评估员越权、本人自审、跨机构审核拒绝、指定表退回、修改原因、过期审核、重复归档、正式记录防覆盖、授权更正、旧版回读、重复到诊、改期取消和评分条件判断。还直接点击审核通过、正式归档、查看报告和打印预览。人为令第二张公共答卷写入失败后，本地正式记录、公共答卷和归档快照全部回滚，任务保持待归档。

用第一阶段演示数据库副本执行 record-report-integration-test.exe --upgrade-fixture，连续初始化两次，只产生一份备份。[九表双向差集均为空](phase-2/migration.log)。另有 migration 测试执行备份恢复。升级前数据库副本由 VACUUM INTO 创建，扩展表 review_events、archived_forms、followups 与本地工作流版本更新使用事务。异常时关闭客户端，保留故障目录，另建空目录复制迁移前 .bak 为 ad-scale.db，将 AD_SCALE_DATA_DIR 指向恢复目录，用原版本核对后再切换。不要用第一阶段客户端写入第二阶段库。

规范包 9 个 SHA256 校验通过。src/storage/unified 相对第一阶段无差异。以下对象分别运行 tests/verify_unified.py，官方九类异常全部为零。两种 21 套样本的补录字段不同，因此明细数不同。

|验证对象|公共答卷|明细|
|---|---:|---:|
|[21 套界面录入后整组审核归档导出](phase-2/archived21.log)|24|289|
|[更正与复测后的临床流程样本](phase-2/clinical.log)|4|40|
|[完整字段基线本地库](phase-2/regression.log)及[交换库](phase-2/exchange.log)|24|777|
|[第二阶段演示库](phase-2/demo.log)|103|1016|

演示库共 2 院、10 名虚构患者、60 项任务、130 个任务项、88 份归档表、10 条预约、142 条审核事件、336 条审计记录。108 条本地评估包括原有 20 条评估，另有新任务候选稿独立存储。完整性检查返回 ok，外键检查无异常。工作台按当前机构统计。

三种报告使用同一文档渲染和 PDF 输出流程。[单量表](phase-2/report-0.pdf)、[综合评估](phase-2/report-1.pdf)、[历史对比](phase-2/report-2.pdf)由独立集成测试的虚构样本生成，均为一页 A4。已检查中文文本提取和渲染，综合样本为更正前的第一版，对比样本使用更正后的第二版及随访。

## 交付边界

打包为本机 Windows x64 Debug 演示构建，windeployqt 收集依赖。移除开发工具 PATH 后用 Windows 原生插件运行打包版并遍历导航，返回码 0。ZIP 共 31 项，完整性检测通过，SHA256 为 0E9103E60CF8529B2D3569BC4CE41B9F75CB6505B212EA90CD0DED5136BF7730。未在另一台电脑测试，未使用实体打印机。编译时 QXlsx 有 Qt 私有头版本提示，部署工具报告缺失可选 Direct3D 12 编译库，当前 Widgets 窗口实际启动通过。

审核身份通过课程演示控件切换。业务服务对传入身份、机构和任务状态进行校验，不能替代真实登录、全系统权限及审计保护。原有查询统计仍保留跨院查询。只使用虚构数据，不作为临床诊断或真实医院部署依据。
