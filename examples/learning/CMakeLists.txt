# 教程配套实验代码
# 每个 unit-XX/ 子目录包含该章节的独立可运行实验

# Unit 00: Linux 基础
if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/unit-00/CMakeLists.txt)
    add_subdirectory(unit-00)
endif()

# Unit 01: 进程隔离
if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/unit-01/CMakeLists.txt)
    add_subdirectory(unit-01)
endif()

# Unit 02: 文件系统隔离
if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/unit-02/CMakeLists.txt)
    add_subdirectory(unit-02)
endif()

# Unit 03: 资源限制
if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/unit-03/CMakeLists.txt)
    add_subdirectory(unit-03)
endif()

# Unit 04: 安全过滤
if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/unit-04/CMakeLists.txt)
    add_subdirectory(unit-04)
endif()

# Unit 05: 网络与状态机
if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/unit-05/CMakeLists.txt)
    add_subdirectory(unit-05)
endif()

# Unit 06: 性能与工程
if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/unit-06/CMakeLists.txt)
    add_subdirectory(unit-06)
endif()

# Unit 07: 性能优化
if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/unit-07/CMakeLists.txt)
    add_subdirectory(unit-07)
endif()

# Unit 08: Rootless 容器
if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/unit-08/CMakeLists.txt)
    add_subdirectory(unit-08)
endif()
