# libcell tests

# ---- 用户态测试（不需要 root）----
add_executable(test_cell_config test_cell_config.cpp)
target_link_libraries(test_cell_config PRIVATE cell)
add_test(NAME test_cell_config COMMAND test_cell_config)

# ---- 特权测试（rootless 模式也可运行）----
add_executable(test_cell_lifecycle test_cell_lifecycle.cpp)
target_link_libraries(test_cell_lifecycle PRIVATE cell)
add_test(NAME test_cell_lifecycle COMMAND test_cell_lifecycle)

# ---- cgroup 测试（rootless 模式下自动跳过 cgroup 相关用例）----
add_executable(test_cgroup test_cgroup.cpp)
target_link_libraries(test_cgroup PRIVATE cell)
add_test(NAME test_cgroup COMMAND test_cgroup)

# ---- seccomp 测试（rootless 模式也可运行）----
add_executable(test_seccomp test_seccomp.cpp)
target_link_libraries(test_seccomp PRIVATE cell)
add_test(NAME test_seccomp COMMAND test_seccomp)

# ---- 状态机测试（不需要 root）----
add_executable(test_state_machine test_state_machine.cpp)
target_link_libraries(test_state_machine PRIVATE cell)
add_test(NAME test_state_machine COMMAND test_state_machine)

# ---- Pool + ResourceUsage 测试（部分需要 sudo）----
add_executable(test_pool_resource test_pool_resource.cpp)
target_link_libraries(test_pool_resource PRIVATE cell)
add_test(NAME test_pool_resource COMMAND test_pool_resource)

# ---- Rootless 测试（不需要 root）----
add_executable(test_rootless test_rootless.cpp)
target_link_libraries(test_rootless PRIVATE cell)
add_test(NAME test_rootless COMMAND test_rootless)
set_tests_properties(test_rootless PROPERTIES LABELS "rootless")
