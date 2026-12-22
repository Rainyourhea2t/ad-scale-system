# AD 量表评估系统

2026 年秋季软件工程课程项目。医护人员在线下完成测评后，用本系统录入结果、管理患者档案、查询历史评估并导出数据。图片题使用纸质材料，总分由测评人员填写，系统不自动诊断。

**当前阶段为三人联合验收。** 21 套表单均通过自动化窗口测试。查阅 [21 套量表统一录入规则（Excel）](docs/21套量表统一录入规则.xlsx)，按量表编号筛选题目、选项、必填条件和公共字段。评分范围与精度以公共字典 v1.0.0 为准。

## 当前进度

建档 → 选择医院、患者和量表 → 保存草稿 → 继续填写 → 正式提交 → 查询、统计与导出。

| 模块 | 已实现 | 仍需验证或补齐 |
| --- | --- | --- |
| 患者与量表 | 新建、修改、回显患者资料。根据共享 JSON 生成表单，支持条件题、多选、缺失原因、草稿和更正 | 特殊组合题、各量表题干及单位、漏填定位 |
| 本地存储 | SQLite 保存和读取、旧库备份升级、历史圈号兼容、JSON 导入及冲突回滚 | 旧数据边界情况、医院维护与账号权限隔离 |
| 统一数据库 | 正式提交和导入在同一事务内写入公共表，支持答卷拆分、脱敏编号、修订检查、作废与恢复接口 | 作废恢复页面、跨表重复录入识别、多人并发更正 |
| 查询与导出 | 按患者、医院、量表、日期和状态筛选，查看详情，导出 Excel、本地 JSON 和脱敏公共结果 | 跨院同号场景、脱敏导出逐字段复核、其他电脑部署验证 |

**统计口径**　一次完整 SCD 评估可生成基线资料、SCD-Q9、HAMD-17、诊断与随访四份公共答卷。此时患者人数为 1，实际评估次数为 1，公共答卷数为 4。草稿只保存在本地。

**字段覆盖**　本组 21 套量表对应 22 个公共编码，覆盖其中 870 个字段路径里的 867 个。出生日期 a3、封面诊断 cover_diagnosis 和既往史自由文本 b13 按本地隐私边界保留。其余四份表单超出本轮 21 套范围。原有 460 项按血压、酒量分项后共 464 行，其中 419 行配置转换，12 行属本地管理或隐私，33 行保留本地分数。另有 496 项可选纸表补录。详见[逐套覆盖表](docs/21套量表覆盖核对.csv)。 [字段映射清单](docs/量表字段映射清单.csv)

## 下一阶段分工

| 负责人 | 优先任务 | 验收方式 |
| --- | --- | --- |
| A · 田欢欢 | 以 [entry.cpp](src/pages/entry.cpp) 为主，逐套复核21 套量表的题序、选项、单位和纸质图片题对应关系，完善组合题、条件联动及缺失原因控件 | 每套用虚构患者完成一次填写、暂存、重新打开、提交和详情核对，记录题号与差异 |
| B · 徐小杰 | 维护[共享量表定义](src/storage/scales)与[存储服务](src/storage)，复核历史 A9 编码、血压和饮酒量分项、精度与条件规则，补充旧库迁移和导入冲突测试 | 对照升级前后记录，验证重复导入、异常回滚、重启回显。与 A 确认页面和存储共用同一套规则 |
| C · 吴虹霖（组长） | 维护[公共结果转换](src/storage/unified)和[查询统计](src/pages/searchpage.cpp)，复核公共字段和原答授权，协调访视编号、跨表去重、作废恢复和跨院权限，负责合并与部署 | 复核脱敏导出与统计数量，补测跨院同号、同日复测及并发更正，在其他电脑运行并复跑官方脚本 |

发现字段差异时，A 提供题号和原表依据，B 更新本地定义及校验，C 核对公共映射并复跑验收。涉及接口变更时同步更新 [service_contract.h](src/shared/service_contract.h)。

## 本地运行

项目使用 C++17、Qt 6 Widgets、CMake、Ninja、SQLite 和 QXlsx。已验证的 Windows 环境为 Qt 6.12.0、MinGW 13.1、SQLite 3.53.4。

1. 在 VS Code 打开包含 `CMakeLists.txt` 的仓库根目录。参照[预设模板](docs/CMakeUserPresets.example.json)创建本机 `CMakeUserPresets.json`，按安装位置修改路径，选择 `local-debug`。详见 [VS Code 配置说明](docs/VSCode配置说明.md)。
2. 将 Qt、MinGW、CMake 和 Ninja 的可执行文件目录加入当前终端的 PATH。首次配置需联网下载固定版本的 QXlsx。
3. 在仓库根目录执行以下 PowerShell 命令。这里使用独立的课程演示数据目录，首次运行时添加两家虚构医院。

```powershell
cmake --preset local-debug -DAD_SCALE_BUILD_TESTS=ON
cmake --build --preset local-debug -j 6
$env:AD_SCALE_DATA_DIR = Join-Path $PWD 'build/course-demo'
.\build\local-debug\ad-scale-system.exe --seed-demo
.\build\local-debug\ad-scale-system.exe
```

在“患者管理”保存患者，双击已有档案可修改。进入“量表填写”选择医院和患者，展开量表下拉框后上下滚动即可查看全部 21 项。选择历史草稿可继续填写。

### 两种演示方式

- **验证真实存储**　在正常启动的“查询统计”页选择“导入数据…”，打开 [MoCA-B 仿真包](sample-data/mocab-v1/mocab-demo-v1.json)。包含 2 家虚构医院、10 名患者和 20 条记录，其中 15 条已提交、5 条草稿。重复导入会跳过相同对象。详见[仿真数据说明](sample-data/mocab-v1/README.md)。
- **快速演示查询**　运行 `.\build\local-debug\ad-scale-system.exe --demo`。固定样例含 2 位患者、3 份记录。选择“演示医院二”和“DEMO-01”，应查到 1 位患者、1 份已提交记录。导出的 Excel 明细和统计应与查询结果一致。

本地 JSON 交换包包含患者档案，Excel 用于业务报表。需要公共结果时使用“导出脱敏结果…”并选择统一结果库 v1.0.0。详见[跨组核对说明](docs/跨组核对说明.md)。跨组使用前复核字段授权和脱敏范围。

## 测试与验收

```powershell
ctest --test-dir build/local-debug --output-on-failure
```

集成版 9 项自动化测试全部通过。窗口测试覆盖建档、21 套量表草稿回显与提交，存储及查询测试另行覆盖独立进程重启。官方 SQLite 脚本在独立连接中检查了 Qt 生成的虚构样本，含 1 位患者、21 次评估、24 份公共答卷和 777 条明细，9 类问题均返回零行。字段临床含义和未采集项目仍需人工复核。

运行官方验收需要 Python 3。先运行上面的构建命令，再在同一个 PowerShell 终端执行：

```powershell
$env:AD_AUDIT_COPY = Join-Path $PWD ("build/audit-" + [guid]::NewGuid() + ".db")
.\build\local-debug\multi-scale-test.exe
python tests/verify_unified.py $env:AD_AUDIT_COPY
```

[统一数据库接入与验收说明](docs/统一数据库接入说明.md) · [老师发布的原始规范](src/storage/unified/spec/README.md) · [数据导入与合并](docs/数据导入与合并.md)

## 协作约定

从最新 `main` 创建功能分支，完成测试后通过合并请求（PR）提交，说明改动范围、测试结果和待确认项。新增 C++ 源文件时同步更新 `CMakeLists.txt`。修改映射后运行 `python src/storage/unified/generate.py` 重建规则和对照表，再编译并验收。

仓库只提交源码、共享配置、文档和虚构样例。本机预设、构建产物、业务数据库和真实患者资料留在本地。
