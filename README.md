# ad-scale-system

26秋软件工程课程项目：老年痴呆症量表输入系统。使用 C++17、Qt 6 Widgets 和 CMake，在 VS Code 中开发。

## 当前完成情况

本地集成版已接入患者建档、21 套动态表单、SQLite 保存、公共结果转换、导入、查询及导出。SCD、MoCA-B 已通过窗口流程测试。运行步骤、字段边界和待验事项见 [统一数据库接入说明](docs/统一数据库接入说明.md)。

## 成员与文件位置

| 成员 | 主要文件 | 工作 |
|---|---|---|
| A 田欢欢 | `src/pages/patientpage.*`、`src/pages/assessmentpage.*` | 患者资料与量表填写页面 |
| B 徐小杰 | `src/storage/` | 实现公共接口中的数据校验、存储、查询、导入 |
| C 吴虹霖 | `src/mainwindow.*`、`src/pages/searchpage.*`、`src/reports/` | 主窗口、查询统计、导出和整合 |

`src/shared/service_contract.h` 是公共数据与函数声明，三人共同遵守。`docs/数据与调用标准-v1.0.md` 解释详细规则。

## 在当前C成员电脑运行

本机项目目录：`D:/project/ad-scale-system`。在VS Code打开此文件夹，后续在这个目录开发。

1. 在 VS Code 中打开本项目根文件夹（能看到 `CMakeLists.txt` 的这一层）。
2. 按 `Ctrl+Shift+B` 配置并编译，或在“运行和调试”中选择“运行量表系统（C++ / Qt）”。
3. 按 `F5` 调试运行，或按 `Ctrl+F5` 运行。若安装了 `C/C++ Compile Run` 插件，先在扩展页对本项目选择“禁用（工作区）”，并按提示重启扩展；该插件会占用F5并只编译当前文件，不适用于本Qt工程。

已为当前电脑准备本地配置：Qt `D:/qt/6.12.0/mingw_64`，MinGW 13.1 `D:/qt/Tools/mingw1310_64`，CMake和Ninja均使用Qt安装目录下的版本。本机路径配置不上传GitHub。

## 任务三演示与联调

在 VS Code 左侧打开“运行和调试”，选择“任务三演示（含示例数据）”，点绿色运行按钮。也可以按 `Ctrl+Shift+B` 编译后，在项目根目录用 PowerShell 运行以下命令：

```powershell
$env:PATH = 'D:/qt/6.12.0/mingw_64/bin;D:/qt/Tools/mingw1310_64/bin;' + $env:PATH
.\build\local-debug\ad-scale-system.exe --demo
```

演示数据共 2 位患者、3 份记录，其中 1 份草稿、2 份已提交。选择“演示医院二”和量表“DEMO-01”后点击“查询”，应显示 1 位患者、1 份已提交记录。导出的 JSON 包包含 2 家医院（登记医院和评估医院）、1 位患者和 1 份评估。

点击“导出 Excel…”，在生成的 .xlsx 中检查“查询明细”只有 1 条已提交记录，“统计汇总”的记录数和已提交数均为 1。CMake 首次配置时会下载固定版本的 QXlsx 到构建目录，之后可复用该目录中的依赖。

B 的实现交付后，在 `src/main.cpp` 的正常启动路径中创建实际的 `IRecordService` 实例并传给 `MainWindow`，然后用正式录入的数据验证查询、导出和导入。导入入口调用同一个数据服务的 `importData()`，由 B 的实现处理校验与合并。

## A、B首次配置

1. 安装与小组一致的Qt和配套编译器，以及CMake和Ninja；在VS Code安装仓库推荐的扩展。
2. 参照 `docs/CMakeUserPresets.example.json`，在项目根目录新建 `CMakeUserPresets.json`，填写自己电脑的安装路径。模板路径仅为C成员电脑的示例，不能不经检查直接照用。
3. 在VS Code的CMake设置里指定自己电脑的CMake位置；运行 `CMake: Select Configure Preset` 选择 `local-debug`，再配置和构建。运行程序时，Qt与对应编译器的 `bin` 目录都应在该进程的PATH中。

具体本地文件用途见 `docs/VSCode配置说明.md`。

## 协作规则

从最新 `main` 建立功能分支，提交修改后通过PR合并。当前基础工程位于 `feature/qt-starter` 分支。新增 `.cpp` 文件时，要把它加入根目录的 `CMakeLists.txt`。

`build/` 是编译产物，`CMakeUserPresets.json` 和 `.vscode` 内的本机路径配置已忽略。代码在 `src/` 中，运行说明与约定在 `docs/` 中。

## 可导入的仿真数据

B 的真实存储服务已接入正常启动路径。课堂演示与跨电脑交换可使用 [MoCA-B 仿真数据包](sample-data/mocab-v1/README.md)：2 家虚构医院、10 名患者、20 条记录（15 条正式提交、5 条草稿）。以正常模式启动，在“查询统计”→“导入数据…”选择 `sample-data/mocab-v1/mocab-demo-v1.json`，导入后数据保存在本地；重复导入跳过相同对象。文件和操作说明随仓库提供，无需修改本机路径。

此包与 `--demo` 模式的固定演示数据分开，另附冲突和非法分值案例供验收。完整说明、预期数量及测试命令见上述链接。
