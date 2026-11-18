# VS Code配置说明

## 文件的作用

- `main.cpp`：程序入口，负责启动Qt应用和主窗口。
- `.cpp`：C++实现文件；`.h`：类型和函数声明。当前三个页面都由C++创建，没有使用其他编程语言实现窗口。
- `CMakeLists.txt`：项目编译说明，不是业务代码。
- `CMakePresets.json`：团队共享的编译基础配置。
- `CMakeUserPresets.json`：每台电脑单独填写的Qt、编译器等位置，Git忽略此文件。
- `.vscode/settings.json`：本机CMake程序位置与编辑器设置。
- `.vscode/tasks.json`：本机“配置 Qt 项目”和“构建 Qt 项目”任务。
- `.vscode/launch.json`：本机调试运行配置，含Qt动态库位置和调试器位置。

## 当前电脑

当前工程使用Qt 6.12.0及其配套MinGW 13.1，不使用另一个 `D:/MinGW` 目录中的旧编译器。Qt和编译器应采用配套版本。

项目已迁移至 `D:/project/ad-scale-system`，并在新目录重新生成全部编译缓存。已验证连续配置和完整编译成功，因此本机配置任务使用普通配置，保留增量编译。后续请打开这个新目录开发。

按F5会先配置、编译，再通过GDB启动。Qt窗口打开后，可以点击顶部三个标签切换页面。关闭窗口即可结束程序。

若安装了 `C/C++ Compile Run`（发布者 `danielpinto8zz6`），请在扩展页点击它的齿轮，选择“禁用（工作区）”，并按提示重启扩展。它注册的F5会只编译当前.cpp文件，无法自动带上整个Qt工程的依赖。本项目使用“运行和调试”中的“运行量表系统（C++ / Qt）”配置。

若只查看代码，可打开 `src/main.cpp`、`src/mainwindow.cpp` 和三个 `src/pages/` 页面。业务功能按README的分工继续添加。

## 队友电脑

队友从GitHub克隆后，复制 `docs/CMakeUserPresets.example.json` 为根目录的 `CMakeUserPresets.json` 并修改所有安装路径，包括environment中的PATH。确认 `mingw_64` 目录对应自己的Qt版本。

若使用CMake Tools按钮，先在设置中指定本机的CMake路径，再选择 `local-debug` 配置。若希望使用F5，可参考C成员的本机配置自行建立launch.json和tasks.json；各自的绝对路径保留在本机。

编译后直接双击exe可能缺少Qt动态库。开发时通过配置好PATH的VS Code运行；后续独立交付的打包工作由C另行处理。
