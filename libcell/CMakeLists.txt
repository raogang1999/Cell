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

# 暂时用一个占位源文件，Phase 1 替换为真正的实现
target_sources(cell PRIVATE src/placeholder.cpp)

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
