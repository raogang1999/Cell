/// @file pool_concept.cpp
/// @brief Unit 6 学习示例：用 std::queue + mutex 实现泛型对象池
/// 编译: g++ -std=c++20 -o pool_concept pool_concept.cpp

#include <cstdio>
#include <mutex>
#include <queue>
#include <string>

/// 泛型对象池
template <typename T>
class ObjectPool {
  public:
    explicit ObjectPool(size_t max_size) : max_size_(max_size) {}

    /// 放入对象
    bool put(T obj) {
        std::lock_guard lock(mutex_);
        if (pool_.size() >= max_size_) return false;
        pool_.push(std::move(obj));
        return true;
    }

    /// 取出对象
    bool get(T& out) {
        std::lock_guard lock(mutex_);
        if (pool_.empty()) return false;
        out = std::move(pool_.front());
        pool_.pop();
        return true;
    }

    size_t available() const {
        std::lock_guard lock(mutex_);
        return pool_.size();
    }

  private:
    std::queue<T> pool_;
    mutable std::mutex mutex_;
    size_t max_size_;
};

int main() {
    printf("=== Object Pool Demo ===\n\n");

    ObjectPool<std::string> pool(3);

    // 预填充
    pool.put("container-001");
    pool.put("container-002");
    pool.put("container-003");
    printf("Pool filled: available=%zu\n", pool.available());

    // 获取
    std::string id;
    if (pool.get(id)) {
        printf("Acquired: %s (remaining=%zu)\n", id.c_str(), pool.available());
    }
    if (pool.get(id)) {
        printf("Acquired: %s (remaining=%zu)\n", id.c_str(), pool.available());
    }

    // 归还
    pool.put("container-001");
    printf("Returned container-001 (available=%zu)\n", pool.available());

    // 超过容量
    pool.put("container-002");
    pool.put("container-004");
    bool ok = pool.put("container-005");
    printf("Put container-005: %s (pool limit=3)\n", ok ? "OK" : "FULL");

    printf("\nKey insight: acquire O(1), release O(1), thread-safe\n");
}
