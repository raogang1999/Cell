/// @file overlay_demo.cpp
/// @brief Unit 6 学习示例：手动挂载 OverlayFS 并验证 CoW 行为
/// 需要 root: sudo ./overlay_demo
/// 编译: g++ -std=c++20 -o overlay_demo overlay_demo.cpp

#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sys/mount.h>
#include <unistd.h>

namespace fs = std::filesystem;

int main() {
    printf("=== OverlayFS Demo ===\n\n");

    if (getuid() != 0) {
        printf("This demo requires root. Run with: sudo ./overlay_demo\n");
        return 1;
    }

    // 准备目录
    const char* base = "/tmp/overlay_demo";
    std::string lower  = std::string(base) + "/lower";
    std::string upper  = std::string(base) + "/upper";
    std::string work   = std::string(base) + "/work";
    std::string merged = std::string(base) + "/merged";

    fs::remove_all(base);
    fs::create_directories(lower);
    fs::create_directories(upper);
    fs::create_directories(work);
    fs::create_directories(merged);

    // 在 lower 层创建只读文件
    {
        std::ofstream f(lower + "/readonly.txt");
        f << "I am from the lower layer (read-only)";
    }
    {
        std::ofstream f(lower + "/will_modify.txt");
        f << "Original content from lower";
    }

    printf("1. Lower layer files:\n");
    printf("   readonly.txt    = 'I am from the lower layer (read-only)'\n");
    printf("   will_modify.txt = 'Original content from lower'\n\n");

    // 挂载 OverlayFS
    std::string opts = "lowerdir=" + lower +
                       ",upperdir=" + upper +
                       ",workdir=" + work;
    if (mount("overlay", merged.c_str(), "overlay", 0, opts.c_str()) < 0) {
        printf("mount overlay failed: %s\n", strerror(errno));
        printf("(OverlayFS might not be available in this kernel)\n");
        fs::remove_all(base);
        return 1;
    }

    printf("2. Overlay mounted at %s\n\n", merged.c_str());

    // 读取 —— 透明访问 lower 层
    {
        std::ifstream f(merged + "/readonly.txt");
        std::string content;
        std::getline(f, content);
        printf("3. Read from merged: readonly.txt = '%s'\n", content.c_str());
    }

    // 写入 —— CoW: 修改 will_modify.txt → 复制到 upper
    {
        std::ofstream f(merged + "/will_modify.txt");
        f << "Modified content (written to upper via CoW)";
    }
    printf("4. Modified will_modify.txt via merged view\n");

    // 验证：lower 不变，upper 有副本
    {
        std::ifstream f(lower + "/will_modify.txt");
        std::string content;
        std::getline(f, content);
        printf("   Lower still: '%s'\n", content.c_str());
    }
    {
        std::ifstream f(upper + "/will_modify.txt");
        std::string content;
        std::getline(f, content);
        printf("   Upper copy:  '%s'\n", content.c_str());
    }

    // 创建新文件 —— 直接写入 upper
    {
        std::ofstream f(merged + "/new_file.txt");
        f << "Brand new file (only in upper)";
    }
    printf("\n5. Created new_file.txt via merged view\n");
    printf("   Exists in upper: %s\n",
           fs::exists(upper + "/new_file.txt") ? "yes" : "no");
    printf("   Exists in lower: %s\n",
           fs::exists(lower + "/new_file.txt") ? "yes" : "no");

    // 删除 —— whiteout
    fs::remove(merged + "/readonly.txt");
    printf("\n6. Deleted readonly.txt via merged view\n");
    printf("   Still in lower: %s\n",
           fs::exists(lower + "/readonly.txt") ? "yes" : "no");

    // 卸载并清理
    umount2(merged.c_str(), MNT_DETACH);
    fs::remove_all(base);

    printf("\n--- Summary ---\n");
    printf("Read:   transparent pass-through to lower (zero-copy)\n");
    printf("Write:  copy-on-write from lower to upper\n");
    printf("Create: direct to upper only\n");
    printf("Delete: whiteout in upper, lower untouched\n");
    printf("Benefit: 100 containers share 1 lower, each has tiny upper\n");
}
