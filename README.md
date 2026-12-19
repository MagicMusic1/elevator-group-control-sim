# 公寓楼电梯群控与应急调度模拟系统

C 语言课程综合实践项目：模拟一栋 16 层、4 个区、每区 5 台（共 20 台）电梯的群控调度。每个 tick 为 5 秒、移动一层，包含普通候梯请求、就近/人数优先的群控派梯、FIFO 批量预约、满载 10 秒报警、高峰 30 秒保持、检修限制、C5 消防梯救援、审计统计、二进制快照与运行日志。

## 仓库内容

- [`08_电梯群控模拟系统/`](<08_电梯群控模拟系统/README.md>)：C 源码、头文件、15 个自动化测试（755 个检查点）、设计/分工/测试/答辩文档，以及 CMake 与 Dev-C++ 工程。**完整说明见该目录的 README。**
- `09_artifacts/tests_run/`：GCC 15.2.0、TDM-GCC 9.2.0 与 CMake 构建的测试日志，以及菜单演示输入/输出。
- `09_artifacts/screenshots/`：Dev-C++ 构建成功截图，以及已知显示限制/路径问题的证据截图。
- `09_artifacts/demo_run/`、`09_artifacts/devcpp_demo/`：菜单脚本端到端演示的输入、输出、快照与运行日志。

> 本机编译产物（`09_artifacts/build/` 下的 `.exe`、`.o` 和 CMake 缓存）没有提交；按项目 README 的步骤重新编译即可生成。文档中 `..\09_artifacts\build\...` 指的就是这个本地构建目录。

> 首次进行命令行编译前，请先创建 `09_artifacts/build` 目录（CMake 会自动创建自己的构建目录）。

## 验证结果

- 自动化测试：15 个测试、755 个检查点，三份日志均为 `755 checks, 0 failures`。
- 编译器：CLion 2026.2.2 自带 GCC 15.2.0 与 Embarcadero Dev-C++ 6.3 自带 TDM-GCC 9.2.0。
- 工程构建：CMake/ninja 与 Dev-C++ 6.3 工程（F12）均构建成功。
- 端到端菜单演示：CMake 与 Dev-C++ 构建程序的输出逐字节一致。

测试日志入口：[test_core_clion.log](<09_artifacts/tests_run/test_core_clion.log>)、[test_core_devcpp.log](<09_artifacts/tests_run/test_core_devcpp.log>)、[test_core_cmake.log](<09_artifacts/tests_run/test_core_cmake.log>)。

## 环境说明

- 课程模板原推荐 Dev-C++ 5.4.0 / MinGW GCC 4.7.2；本机没有该版本，未验证。实际验证环境为 CLion 2026.2.2 与 Embarcadero Dev-C++ 6.3。
- 界面字符串为英文 ASCII，源码注释为中文（UTF-8 无 BOM）。Embarcadero Dev-C++ 6.3 的编辑器会把多行块注释中的中文显示为空白（不影响文件内容、编译与运行）；详见项目 README 和测试说明。
