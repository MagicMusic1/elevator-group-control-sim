# 公寓楼电梯群控与应急调度模拟系统

《计算思维与问题求解 A》综合实践项目（3 人小组）。程序用 C 语言实现一个控制台模拟：4 个区（A–D）、每区 5 台电梯（共 20 台）、16 层楼；支持正常候梯请求、空闲梯群控派梯、顺路接人、满载报警、高峰 30 秒保持、检修、唯一消防梯 C5 的消防模式与救援请求、审计统计、快照存取和运行日志。

> 首次运行前请先看下面“编译与运行”中的数据文件路径说明：程序用相对路径保存 `elevator_data.dat` 和 `elevator_log.txt`，文件位置取决于**工作目录**。
> 目录约定：`08_电梯群控模拟系统` 只放源码、文档和工程文件；编译产物、CMake 中间文件、测试日志、演示运行数据统一放在隔壁的 `..\09_artifacts\`（见第 9 节）。

## 1. 已实现的功能

- **请求管理**：录入普通请求（区、起始层、目标层、人数）和消防救援请求（仅消防模式开启时）；列出活动/全部请求。
- **电梯状态**：20 台电梯的楼层、状态（IDLE/TO_PICKUP/IN_SERVICE/MAINTENANCE）、载客数、满载报警剩余时间、消防梯标记。
- **群控调度**：空闲梯按“空驶距离→候梯人数→最早到达→楼层→上/下行→梯号”选层；按请求创建顺序（FIFO）成批预约，最多载 10 人；去接人途中不接其他请求；载客途中可顺路接本区同层同向、未分配且未触发高峰保持的普通请求。
- **高峰 30 秒规则**：07:00–08:00、11:30–13:30、17:00–18:00，同区/同层/同向未分配普通乘客 ≥8 人触发 30 秒保持（6 个 5 秒 tick），期间不向该层派空闲梯、不顺路接人；被接走一批后仍 ≥8 人则续期，否则解除。
- **满载报警**：载客达到容量时触发 10 秒（2 tick）报警；报警期间不派新单、不顺路接人，但继续送已上车乘客。
- **检修**：仅空闲且空载的电梯可进入；检修梯不参与派单；消防模式中 C5 不可进入检修，C5 检修中不能开启消防模式。
- **消防模式**：消防梯固定为 C5（C 区 5 号，id 14）。开启后 C5 先完成当前普通任务，此后只服务救援请求；消防模式只在 C5 空闲且没有未完成救援请求时允许结束。其他 19 台电梯继续普通调度。
- **审计统计**：普通/救援/合计的请求数、候梯数、载客中数量、完成数、已送达人数、平均等待、最长等待；电梯利用率、空驶次数、空驶楼层距离、满载报警次数、各状态电梯数。
- **文件保存**：二进制快照 `elevator_data.dat`（magic、version、sizeof(SimState)、SimState，读入前校验）、追加式文本运行日志 `elevator_log.txt`；菜单可手动保存/读取，退出时自动保存。
- **异常处理**：输入行过长、非数字、越界、起止层相同、人数非法、请求表满 512 条、快照文件缺失/损坏/版本不符均有提示；坏快照不会覆盖当前状态。

程序界面字符串（菜单与提示）保持英文 ASCII；源码注释已全部改为中文，C 源文件以 UTF-8（无 BOM）保存。CLion 默认按 UTF-8 读取；Embarcadero Dev-C++ 6.3 编译运行不受影响，但其编辑器会把多行块注释中的中文显示为空白（单行块注释正常，文件内容未损坏，见 `..\09_artifacts\screenshots\devcpp_multiline_zh_comment_display_issue.png`）；Dev-C++ 5.4.0 未验证。中文规则与设计说明放在本文档和 `docs/`。

## 2. 编译与运行

### 2.1 CLion 2026.2.2（本机已验证）

1. 用 CLion 打开本文件夹 `08_电梯群控模拟系统`（选择 CMake 项目，等待 CMake 配置完成）。
2. 在 `Settings → Build, Execution, Deployment → CMake` 中把 Build directory 设为 `C:\Users\37574\Desktop\C语言作业\09_artifacts\build\cmake_clion`（若你移动了作业文件夹，就改成对应的 `09_artifacts` 路径），这样 CLion 不会在本目录下再生成 `cmake-build-debug`。
3. 运行配置选择 `elevator_sim`，点击 Run。`CMakeLists.txt` 同时提供 `elevator_test` 测试目标。
4. **工作目录提醒**：CLion 默认运行工作目录是构建目录。`elevator_data.dat` 和 `elevator_log.txt` 会相对于工作目录读写，**不是源码目录**。报告/Demo 前建议在 Run/Debug Configurations 里把 `elevator_sim` 的 Working directory 设为 `$ProjectFileDir$`，或者在 `..\09_artifacts\demo_run` 这样的专用目录里运行可执行文件；不要在 Demo 中途切换目录后仍期待读到旧数据。

命令行等价命令（本机工具链）：

```powershell
& 'C:\Program Files\JetBrains\CLion 2026.2.2\bin\cmake\win\x64\bin\cmake.exe' -S . -B ..\09_artifacts\build\cmake_clion -G Ninja `
  -DCMAKE_MAKE_PROGRAM='C:\Program Files\JetBrains\CLion 2026.2.2\bin\ninja\win\x64\ninja.exe' `
  -DCMAKE_C_COMPILER='C:\Program Files\JetBrains\CLion 2026.2.2\bin\mingw\bin\gcc.exe'
& 'C:\Program Files\JetBrains\CLion 2026.2.2\bin\cmake\win\x64\bin\cmake.exe' --build ..\09_artifacts\build\cmake_clion
```

### 2.2 Dev-C++

项目已附带 `elevator_sim.dev`（9 个 `.c` 单元，包含目录 `include`）。用 Dev-C++ 打开该工程并编译运行即可。

- 课程模板推荐使用 Dev-C++ 5.4.0 / MinGW GCC 4.7.2 32-bit；本机没有安装 5.4.0，本次实际用 **Embarcadero Dev-C++ 6.3 / TDM-GCC 9.2.0 64-bit** 测试，两条 GCC 工具链（15.2.0 与 9.2.0）均以 `-std=c99 -Wall -Wextra -pedantic-errors` 编译通过。
- 如果老师的 Dev-C++ 5.4.0 打开 `.dev` 时提示编译器集不同，请在 Tools → Compiler Options 里确认已把编译器命令行加入 Path，并在项目选项的 C 编译器参数中使用 `-std=c99`（工程文件里已设置）；编译后应生成 `elevator_sim.exe`。
- 工程文件的编译输出目录已设为 `..\09_artifacts\build\devcpp\`（对象文件在其 `obj\` 子目录），避免把 `.exe` 和 `.o` 写回源码目录；如果旧版 Dev-C++ 不认这个相对路径，请在 项目 → 项目属性 → 文件/目录 中重新指定输出目录。
- 本机实测（Embarcadero Dev-C++ 6.3 / TDM-GCC 9.2.0）：按 F12 全部重新编译成功，生成 `..\09_artifacts\build\devcpp\elevator_sim.exe`（约 365 KiB）；用菜单脚本运行退出码为 0，stdout 与 CMake 构建的输出逐字节一致，stderr 为空。截图见 `..\09_artifacts\screenshots\devcpp_build_ok.png`（中文注释版构建截图：`..\09_artifacts\screenshots\devcpp_build_ok_zh_comments.png`）。
- 该版本 Dev-C++ 的 make 对含中文的输出目录会生成乱码目录，所以产物目录特意采用纯 ASCII 名称 `09_artifacts`，`.dev` 里的 `ExeOutput`/`ObjectOutput` 也必须保持 ASCII 相对路径；不要改回含中文的路径。编译时 Dev-C++ 会在项目根临时生成 `Makefile.win`（打开工程还会生成 `elevator_sim.layout`），它们都是自动文件，不用提交。
- Dev-C++ 运行时，`elevator_data.dat`、`elevator_log.txt` 会写在运行的**当前工作目录**；若当前目录不合适，请把可执行文件放到 `..\09_artifacts\demo_run\` 之类的目录运行。

只编译官方要求的 9 个源文件（不含测试）的 Dev-C++ 需要文件：`main.c sim.c ui.c request.c elevator.c dispatch.c rules.c stats.c storage.c`。

### 2.3 命令行快速编译

```powershell
# 以下命令在 08_电梯群控模拟系统 目录执行；gcc 需在 PATH 中，或换成 2.1 的 GCC 完整路径
$art = '..\09_artifacts'
gcc -std=c99 -Wall -Wextra -pedantic-errors -Iinclude src\main.c src\sim.c src\ui.c src\request.c src\elevator.c src\dispatch.c src\rules.c src\stats.c src\storage.c -o "$art\build\elevator_sim.exe"
gcc -std=c99 -Wall -Wextra -pedantic-errors -Iinclude src\sim.c src\ui.c src\request.c src\elevator.c src\dispatch.c src\rules.c src\stats.c src\storage.c tests\test_core.c -o "$art\build\test_core_gcc15.exe"
```

## 3. 操作菜单

主菜单输入数字回车：

| 编号 | 功能 |
|---|---|
| 1 | 请求管理：新增普通请求、新增救援请求（消防模式）、列出活动/全部请求 |
| 2 | 推进模拟：单步 5 秒、推进 N 秒（5 的倍数）、推进 N 分钟 |
| 3 | 查看 20 台电梯状态 |
| 4 | 检修管理：进入/退出检修、查看状态 |
| 5 | 消防管理：开启/结束消防模式、查看 C5 状态 |
| 6 | 审计统计 |
| 7 | 保存/读取快照 |
| 8 | 规则摘要 |
| 0 | 保存并退出 |

请求编号从 1 开始递增。1 号梯 = A1，2 号 = A2，…，5 号 = A5，6 号 = B1，…，20 号 = D5；C5 对应编号 15，id 为 14。区输入 1=A、2=B、3=C、4=D。

## 4. 数据文件

| 文件 | 格式 | 说明 |
|---|---|---|
| `elevator_data.dat` | 二进制 | 头部 `unsigned int magic=0x454C5654`, `unsigned int version=1`, `unsigned long stateSize`, 随后是整个 `SimState`。没有文件按空状态启动；损坏/不匹配时拒绝读取。 |
| `elevator_log.txt` | 纯文本追加 | 启动、CALL_ADD、ASSIGN、DISPATCH、BOARD、ALIGHT、FULL_LOAD、MAINT_ENTER/EXIT、FIRE_START/END、RESCUE 等事件；每行带 `[HH:MM:SS]`。 |

快照是原始结构体二进制布局，只保证同一平台、同一编译器/架构下兼容；换 32/64 位或不同编译器时不要依赖旧快照，重新开始模拟即可。

## 5. 自动化测试

测试源码：`tests/test_core.c`，15 个测试函数，**755 个检查点**，覆盖：初始化与时钟、单趟运输、最近空闲梯、人数优先的平局处理、FIFO 批处理、满载报警、普通高峰 30 秒保持与边界、检修限制、消防模式、C5 消防时不接普通请求、消防途中路径与结束后恢复、C5 忙时拒绝结束消防、快照存取、请求参数校验与计数。

本次修复并验证的真实缺陷：`src/elevator.c` 的 `board_opportunistic` 原先把其他区、同层同向且未分配的普通请求也顺路接走（B 区 B1 接走 A 区请求）；已在筛选条件中加入 `if (c->zone != e->zone) continue;`，并修正测试 `test_full_alarm_blocks_boarding` 中一处把上行 `tripDir` 误写为 -1 的期望值。修复后两套 GCC 重新编译并均得到 `755 checks, 0 failures`。

运行结果（已保存）：

- `..\09_artifacts\tests_run\test_core_clion.log`（CLion GCC 15.2.0）：`Summary: 755 checks, 0 failures`
- `..\09_artifacts\tests_run\test_core_devcpp.log`（Embarcadero TDM-GCC 9.2.0）：`Summary: 755 checks, 0 failures`
- `..\09_artifacts\tests_run\test_core_cmake.log`（CMake/ninja 构建的 `elevator_test.exe`，GCC 15.2.0）：`Summary: 755 checks, 0 failures`；三份测试日志内容完全一致
- 以上三份日志在源码注释统一改为中文后重新生成，内容与 SHA-256 保持不变（755 checks, 0 failures），说明中文注释不影响编译和程序行为
- `..\09_artifacts\tests_run\devcpp_build_smoke_output.log`（Dev-C++ 工程所建 `elevator_sim.exe` 的菜单输出，与 CMake 构建输出 SHA-256 均为 `FE8EE0F7E799554265924D0DB25B7CBFE9E4DB28867FE2FC0D5A2B5DF7A42B0D`）
- `..\09_artifacts\demo_run\demo_output.txt`、`elevator_log.txt` 与 `tests_run\demo_smoke_*`：菜单脚本的端到端演示数据、输出和日志

测试命令（在项目根目录执行；测试运行时会创建/删除当前目录的数据文件，所以先进入 `tests_run` 再运行）：

```powershell
$art = '..\09_artifacts'
gcc -std=c99 -Wall -Wextra -pedantic-errors -Iinclude src\sim.c src\ui.c src\request.c src\elevator.c src\dispatch.c src\rules.c src\stats.c src\storage.c tests\test_core.c -o "$art\build\test_core_gcc15.exe"
Push-Location "$art\tests_run"
& '..\build\test_core_gcc15.exe'
Pop-Location
```

CMake 构建后也可直接运行 `..\09_artifacts\build\cmake_clion\elevator_test.exe`；它同样会删除当前目录的数据文件，请在 `tests_run` 这类专用目录中运行。

## 6. 三人功能分工与代码规模

实际行数（物理行，含注释与空行；括号内为非空行）用项目源码统计得到：

| 成员 | 文件 | 物理行 | 非空行 | 主要职责 |
|---|---|---:|---:|---|
| 成员A（主流程） | `include/elevator.h`, `src/main.c`, `src/sim.c`, `src/ui.c`, `src/request.c` | 808 | 739 | 数据结构与接口、菜单与输入、请求增删查、每次推进的顺序控制 |
| 成员B（调度） | `src/elevator.c`, `src/dispatch.c` | 717 | 670 | 电梯运动/上下客/满载报警、普通派梯与高峰保持、消防救援派梯 |
| 成员C（规则与数据） | `src/rules.c`, `src/stats.c`, `src/storage.c` | 618 | 587 | 检修与消防规则、审计统计、快照和日志 |
| 合计 | 10 个源文件（含头文件） | 2143 | 1996 | 测试文件 `tests/test_core.c` 872 行另计 |

平均每人约 700 行，满足课程模板“平均每名学生至少 80 行”；测试、报告、PPT 与视频可再按三人均分。

## 7. 已知简化与边界

- 不做多线程、动画、地图、客户账户、真实银行交易、AI 推荐。
- 电梯无开关门时间、加速度和物理仿真；每 5 秒 tick 移动一层；不做跨区换乘，B/C 区一楼外出通道等原公寓设定不建模。
- 高峰规则按 5 秒 tick 检查，不是按秒实时响应。
- 消防模式仅用唯一消防梯 C5 服务救援请求；其他 19 台电梯继续普通调度。
- 请求表固定最多 512 条；无删除请求功能；“完成”是送达，不区分中途下客。
- 快照是原始结构体，不做跨平台迁移；相对路径数据文件受工作目录影响（见第 2.1 节）。
- 所有数值均为教学模拟，不代表真实电梯控制系统或安全认证。

## 8. 文档与提交物

- [设计说明](docs/设计说明.md)：需求、模块结构、数据结构、调度/高峰/消防/检修/统计/文件算法、伦理与可靠性。
- [三人分工与接口约定](docs/三人分工与接口约定.md)：每人负责的函数、跨模块接口、测试/报告/答辩分工。
- [测试说明与结果](docs/测试说明与结果.md)：15 个测试的覆盖矩阵、命令、日志、真实缺陷发现记录。
- [答辩与报告素材](docs/答辩与报告素材.md)：Demo 脚本、流程图文字版、常见追问与回答、伦理段落。
- 课程报告模板要求、3 人团队如何填写 3/4 成员槽位等，请以老师最新答复为准；模板本身见课程资料 `综合实践报告模板（2026版）.docx`。

## 9. 产物文件夹

产物目录原名含中文，Embarcadero Dev-C++ 6.3 的 make 在写中文输出路径时会生成乱码目录（现象见 `..\09_artifacts\screenshots\devcpp_chinese_output_bug.png`）。因此该目录已改为纯 ASCII 名称 `09_artifacts`，目前包含：

- `..\09_artifacts\build\`：编译产物。`cmake_clion\` 是 CMake/ninja 生成的 `elevator_sim.exe` 与 `elevator_test.exe`；`devcpp\` 是 Dev-C++ F12 构建的 `elevator_sim.exe` 和 `obj\*.o`；根下还有命令行生成的 `elevator_sim_gcc15.exe`、`elevator_sim_gcc9.exe`、`test_core_gcc15.exe`、`test_core_gcc9.exe`；
- `..\09_artifacts\tests_run\`：单元测试日志、菜单演示脚本与输出日志；
- `..\09_artifacts\demo_run\`：CMake 构建程序的菜单演示输入、输出、快照和运行日志；
- `..\09_artifacts\devcpp_demo\`：Dev-C++ 工程构建程序的菜单演示输入、输出、快照和运行日志；
- `..\09_artifacts\screenshots\`：Dev-C++ 编译日志、中文输出路径问题、中文注释版构建结果与多行中文注释显示限制的截图。

`08_电梯群控模拟系统` 目录中的 `src/`、`include/`、`docs/`、`tests/test_core.c`、`CMakeLists.txt`、`elevator_sim.dev`、`README.md` 是源码与文档；最终提交源码时不需要提交 `09_artifacts` 中的 `.exe`、`.o` 或 CMake 缓存，只按老师要求附上需要的测试日志即可。
