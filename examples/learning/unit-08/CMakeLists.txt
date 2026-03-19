# Unit 08 实验代码
# 这些不需要 sudo（User Namespace 允许普通用户运行）

add_executable(u08_clone_userns clone_userns.cpp)
add_executable(u08_rootless_ns rootless_ns.cpp)
add_executable(u08_dev_bind dev_bind.cpp)
