# libcell tests

# ---- 用户态测试（不需要 root）----
add_executable(test_cell_config test_cell_config.cpp)
target_link_libraries(test_cell_config PRIVATE cell)
add_test(NAME test_cell_config COMMAND test_cell_config)

# ---- 特权测试（需要 sudo）----
add_executable(test_cell_lifecycle test_cell_lifecycle.cpp)
target_link_libraries(test_cell_lifecycle PRIVATE cell)

# ---- cgroup 测试（需要 sudo）----
add_executable(test_cgroup test_cgroup.cpp)
target_link_libraries(test_cgroup PRIVATE cell)
