# Windows 上配置 VS Code

从仓库根目录打开项目，确认能看到 `CMakeLists.txt` 和 `.vscode`。无需迁移到固定盘符。程序入口在 `src/main.cpp`，当前主界面通过左侧导航切换业务页面。

## 首次配置

1. 安装 VS Code 的 C/C++ 扩展，以及配套的 Qt 6.12.0 MinGW 64 位、MinGW 13.1、CMake、Ninja 和 GDB。首次配置需要获取 QXlsx。
2. 如果根目录还没有 `CMakeUserPresets.json`，复制[本机配置模板](CMakeUserPresets.example.json)并改成该文件名。把所有 `D:/qt` 替换为自己的 Qt 根目录。已有本机配置时核对路径即可，不要覆盖个人设置。
3. 在 PowerShell 设置用户环境变量，示例路径请换成本机目录。该目录下应有 `6.12.0` 和 `Tools` 两个子目录。

```powershell
[Environment]::SetEnvironmentVariable("QT_ROOT", "D:\qt", "User")
```

4. 完全退出并重新打开 VS Code。在“运行和调试”选择下表配置后按 F5。构建任务先配置、再增量编译，最后由 GDB 启动。

| 启动配置 | 参数 | 适合的操作 |
|---|---|---|
| 临时体验模式（正常退出后清理） | `--trial` | 日常测试。先关闭临床演示，默认 entry1 |
| 临床工作台演示（含完整示例数据） | `--clinic-demo` | 跨重启演示，默认 admin1，修改会保留 |
| 运行量表系统（C++ / Qt） | 无 | 独立业务库，首次建立管理员 |

旧的 `--demo` 为独立只读演示服务，不对应上表的临床演示。详见[操作手册](manual.md)。

## 排查启动问题

- 若 F5 只编译当前文件，检查快捷键冲突，使用“运行和调试”中的项目配置。
- 找不到工具时，对照 [.vscode/tasks.json](../.vscode/tasks.json) 和 [launch.json](../.vscode/launch.json) 核对环境变量，再核对本机预设中的 Qt 和工具链路径。
- 手动运行测试前，将 Qt、MinGW 的 bin 目录以及 CMake、Ninja 所在目录加入当前终端 PATH。按 [README](../README.md) 的命令显式启用测试。安装包构建与验证见 [P1](acceptance/P1.md)。
