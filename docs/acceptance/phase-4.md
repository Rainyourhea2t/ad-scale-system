# 第四阶段 · Windows 验收

> 本文记录当时版本的验收结果。当前覆盖范围与待验证事项见[项目核查](项目核查.md)。

2026-12-23，Windows x64、Qt 6.12.0、MinGW 13.1、CMake、Ninja。在独立分支 `feature/research-access` 上执行。Qt 工具对中文目录处理不稳定，构建使用同一份源码的独立英文路径副本，交付包在中文目录运行。

## 验收范围

| 检查 | 结果 |
| --- | --- |
| local-debug 编译及 CTest | 13/13 通过，[原始输出与统一库检查](phase-4/checks.txt) |
| 旧库升级 | 第一、二阶段演示库各取副本，连续初始化两次，各生成一份备份。分别对 11、14 张原表执行双向 EXCEPT，未见差异，外键检查通过 |
| 公共交换 | 全量样例、21 表归档导出、临床流程导出各执行原版 verify-sqlite.sql 的 9 类检查，均为零异常。导出 SQLite 只含两张公共表。规范目录相对 b3bad06 无差异 |
| 独立运行 | 从 PATH 移除开发工具，以 Windows 平台插件运行打包程序。管理员 1440×800、其他角色 1280×800。四次进程均正常退出 |
| 四角色 | 管理员访问 17 页，评估、审核各 10 页，[审核界面](phase-4/review.png)。[科研账号](phase-4/study.png) 仅 1 页，跨院授权覆盖 80 人、770 条记录。自动截图通过测试模式在演示库调用账号校验，首位管理员手工初始化未做端到端验证 |
| 数据与权限 | 组合查询、字段选择、跨院查询、授权过期、禁用账号、拒绝自改日志、禁用量表后事务释放、审核角色、空答卷检出均通过测试 |
| 报告样例 | [单表](phase-4/report-0.pdf)、[综合](phase-4/report-1.pdf)、[对比](phase-4/report-2.pdf) |

演示数据涵盖 5 院、10 科室、20 账号、200 人、600 项任务和 50 次随访安排。575 项已归档，未开始、草稿、待审、退回、已通过各 5 项。共 2000 个计划项，其中 1925 份归档评估，映射为 2039 份公共答卷、21472 行结果。评估日期相对生成日回溯 729 天。

科研按量表和版本分别汇总。ESS 使用已接入的八项合计，其他表取定义中首个标有总分的数值字段，保留字段编号。没有总分字段的量表另列，未采集值不补零。演示生成器不推导其他量表的临床结论。定义摘要用于检测同版本漂移，停用阻止新建，不转换旧版历史。

## 复验

在配置好本机 Qt、QXlsx 和 local-debug 预设后运行下列命令。测试使用临时目录。旧库核对使用文件副本，运行前退出应用。

```powershell
cmake --build --preset local-debug -j 5
ctest --test-dir build/local-debug --output-on-failure
$root = "$env:LOCALAPPDATA/SoftwareEngineeringGroup/AdScaleSystem"
./build/local-debug/record-report-integration-test.exe --upgrade-fixture "$root/clinic-demo-v2/ad-scale.db"
python tests/verify_unified.py "$root/clinic-demo-v3/ad-scale.db"
```

[备份与回滚](phase-3.md)适用于本地扩展版本 3。审核和授权依赖本机 SQLite 及应用账户，不能抵御拥有数据库文件写权限的人员。未在第二台电脑、实体打印机或真实临床环境验收。切换角色需退出并重新登录。演示密码只用于独立演示库。

## 管理员页面实机截图

[医生工作台](phase-4/00.png) · [患者档案](phase-4/01.png) · [评估任务](phase-4/02.png) · [随访管理](phase-4/03.png) · [草稿管理](phase-4/04.png) · [审核归档](phase-4/05.png) · [量表目录](phase-4/06.png) · [历史评估](phase-4/07.png) · [趋势分析](phase-4/08.png) · [评估报告](phase-4/09.png) · [查询与统计](phase-4/10.png) · [科研数据中心](phase-4/11.png) · [数据质量](phase-4/12.png) · [医院与科室](phase-4/13.png) · [用户与权限](phase-4/14.png) · [操作审计](phase-4/15.png) · [版本管理](phase-4/16.png)
