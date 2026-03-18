# Unit 02 实验代码
# bind_mount 和 pivot_root 需要 sudo 运行
# path_sanitize 不需要 root

add_executable(u02_bind_mount bind_mount_demo.cpp)
add_executable(u02_pivot_root pivot_root_demo.cpp)
add_executable(u02_path_sanitize path_sanitize.cpp)
