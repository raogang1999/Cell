cmake_minimum_required(VERSION 3.20)

# ---- libcell 库 ----
# 目前为空壳，Phase 1 开始逐步添加源文件
add_library(cell STATIC)

target_include_directories(cell
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_compile_features(cell PUBLIC cxx_std_20)

# Linux 特有链接
target_link_libraries(cell PRIVATE pthread)

# ---- 源文件 ----
target_sources(cell PRIVATE
    src/log.cpp
    src/namespace_manager.cpp
    src/mount_manager.cpp
    src/cgroup_manager.cpp
    src/seccomp_filter.cpp
    src/isolation_strategy.cpp
    src/network_manager.cpp
    src/cell_pool.cpp
    src/cell_state.cpp
    src/cell_executor.cpp
    src/cell_manager.cpp
)

# ---- 测试 ----
option(CELL_BUILD_TESTS "Build tests" ON)
if(CELL_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()

# ---- 安装 ----
install(TARGETS cell
    LIBRARY DESTINATION lib
    ARCHIVE DESTINATION lib
)
install(DIRECTORY include/ DESTINATION include)
