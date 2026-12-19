cmake_minimum_required(VERSION 3.10)
project(elevator_sim C)

# 课程项目：语言标准保持保守，使用 C99。
set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

if(MSVC)
    add_compile_options(/W4)
else()
    add_compile_options(-Wall -Wextra -pedantic)
endif()

set(ELEVATOR_SOURCES
    src/main.c
    src/sim.c
    src/ui.c
    src/request.c
    src/elevator.c
    src/dispatch.c
    src/rules.c
    src/stats.c
    src/storage.c
)

add_executable(elevator_sim ${ELEVATOR_SOURCES})
target_include_directories(elevator_sim PRIVATE include)

# 自动化核心测试有自己的 main()，因此单独作为一个构建目标。
# Dev-C++ 工程只需要 ELEVATOR_SOURCES 中列出的 9 个源文件。
add_executable(elevator_test
    tests/test_core.c
    src/sim.c
    src/ui.c
    src/request.c
    src/elevator.c
    src/dispatch.c
    src/rules.c
    src/stats.c
    src/storage.c
)
target_include_directories(elevator_test PRIVATE include)
