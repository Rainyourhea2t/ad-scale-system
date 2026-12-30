# 第一阶段验收记录 · 2026-12-23

> 本文记录当时版本的验收结果。当前覆盖范围与待验证事项见[项目核查](项目核查.md)。

分支 feature/ad-clinical-platform。e8578bf 原样接入新版录入 UI，四个文件复制前后哈希一致。9689273 为验收代码。main 和原工作树未改动。Windows x64、Qt 6.12.0、MinGW 13.1、Ninja、C++17、Qt SQLite、QXlsx 1.5.1.1。

## 操作入口

解压 AD-Phase1-Windows-x64.zip，运行「启动演示.cmd」。实际命令为 ad-scale-system.exe --clinic-demo。直接运行 exe 会打开默认业务库并执行迁移。演示使用独立目录 %LOCALAPPDATA%\SoftwareEngineeringGroup\AdScaleSystem\clinic-demo-v1，首次使用临时目录生成并整体改名，重复打开不重建。关闭应用后用 --archive-clinic-demo 将有正确标记的演示目录整体改名备份，不删除原数据。

本机实测重复打开仍为 2 家虚构医院、10 名患者、20 条原样例记录、10 个任务、30 个计划项和 34 条初始审计事件。全量 600 任务留到第三阶段。任务和历史评估分别计数。

[档案](phase-1/native.png) → [创建任务](phase-1/create.png) → [任务列表](phase-1/评估任务.png) → [录入与暂存](phase-1/editor.png) → [草稿恢复](phase-1/草稿管理.png) → [整组待审](phase-1/tasks.png)。另见[量表目录](phase-1/量表目录.png)和[查询统计](phase-1/查询与统计.png)。独立程序使用 Qt Windows 插件抓取自身窗口，建任务、录入与待审截图来自 Qt 集成测试，使用另一组虚构数据。

## 复现与结果

中文构建目录下 Qt moc 曾报 Invalid argument，实际在 D:/ad-phase1-e8578bf 编译，复用 D:/ad-audit-29dbe7d/qxlsx。将工作树 src、tests、sample-data、CMakeLists.txt、CMakePresets.json 与本机预设复制到独立英文路径。Qt、MinGW、CMake 和 Ninja 所在目录加入 PATH 后执行以下命令。

~~~powershell
cmake --preset local-debug -DAD_SCALE_BUILD_TESTS=ON -DFETCHCONTENT_SOURCE_DIR_QXLSX=D:/ad-audit-29dbe7d/qxlsx
cmake --build --preset local-debug -j 7
ctest --test-dir build/local-debug --output-on-failure
$env:AD_AUDIT_COPY = Join-Path $PWD 'check.db'
ctest --test-dir build/local-debug -R multi-scale --output-on-failure
python tests/verify_unified.py check.db
python tests/verify_unified.py check.db.sqlite
~~~

AD_AUDIT_COPY 使用未占用文件名，测试防止覆盖。核验完成后清除当前终端该变量。

|检查|结果与证据|
|---|---|
|编译、运行|程序与测试编译成功。[CTest 11/11 通过，14.24 秒](phase-1/result.log)。本机打包版移除开发工具 PATH 后，offscreen、windows 两种平台启动均返回 0。未在另一台电脑运行|
|录入与交换|entry-flow 在兼容入口逐套填表、草稿重开、提交，再将这 21 套答案逐项走新任务保存、完成及送审。确认公共答卷数未因新任务增加。独立 multi-scale 核对条件、缺失、特殊分项、导入、作废及回滚等|
|任务专项|workflow 验证模板冲突回滚、跨院与只读任务拒写、旧修订冲突、写入审计失败整笔回滚、重开保留零分、自动暂存、切换 MOCAB 到 ESS 时立即保存、重复送审和送审后写入拒绝、未归档公共表零写入、禁止删除审计|
|迁移|migration 使用虚构数据去除工作流表模拟旧库。两次初始化只生成一份备份和一套历史关联，核对原答案和公共答卷数。从备份复制到另一目录再迁移回读通过。未在用户原库上做破坏性测试|
|公共库|规范包 9 文件 SHA256 匹配，spec 目录对 c618a99 无差异。21 条 → 24 答卷 → 777 明细。[本地库](phase-1/local.log)与[交换库](phase-1/public.log)官方九类检查均零异常|

## 边界与恢复

- 新任务使用 visits、tasks、task_items、task_templates、audit_events、workflow_version。未完成输入可留在本地候选答案，完成及送审时以原规则严格校验。旧版 Submitted 禁止直接回退草稿。新任务只到待审核，归档发布、医生审核、正式报告与随访排程留给第二阶段。历史草稿沿用兼容路径。旧 JSON 包与公共库不包含新任务数据，完整恢复需要本地库备份。
- ESS 1.0 根据[量表发布方的计分说明](https://epworthsleepinessscale.com/about-the-ess/)对 8 个有效的 0–3 分项求和，缺失或越界不计算，手录与合计不符提示复核。结果仅作界面辅助，不替换人工记录。其余 20 套维持原始规则，未推断未经确认的自动公式。未按老师纸表逐题进行人工临床验证。
- 机构选择仅约束本阶段档案列表和任务工作流。当前本地身份不能代表完整登录或角色隔离，历史查询存在跨院数据，限虚构数据。待后续完善审计全覆盖、字段级权限与版本管理。未进行真实磁盘耗尽实验，事务失败由触发器模拟。
- 旧库升级前生成 ad-scale.db.pre-unified-时间戳.bak，升级事务失败回滚。提交后若发生异常，关闭所有实例，保留故障目录，另建空目录并将备份复制为 ad-scale.db，将 AD_SCALE_DATA_DIR 指向该目录，用旧版本核对后再切换。不得让旧版继续写升级库。
- 打包为本机 Debug 演示构建。QXlsx 依赖 Qt 私有头，保持 Qt 构建版本一致。ZIP 共 30 项，完整性检查通过。SHA256 为 651B898F9C248B0C15537788DA6DCF04E516C2016F6A44EB9A41A104258A4651。

软件工程课程原型，未做真实医院上线所需的临床、安全与合规验证。
