cmake_minimum_required(VERSION 3.20)
project(Cell VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

enable_testing()

# ---- 子项目 ----
add_subdirectory(libcell)

# ---- 教程实验代码（可选） ----
option(CELL_BUILD_LEARNING "Build learning examples" ON)
if(CELL_BUILD_LEARNING)
    add_subdirectory(examples/learning)
endif()

# ---- 基准测试（可选） ----
option(CELL_BUILD_BENCHMARKS "Build benchmarks" ON)
if(CELL_BUILD_BENCHMARKS)
    add_subdirectory(benchmarks)
endif()
