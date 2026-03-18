/// @file strategy_demo.cpp
/// @brief Unit 4 实验 2: Strategy 设计模式演示（不需要 root）
///
/// 演示如何用 Strategy 模式替代 if/else 链

#include <cstdio>
#include <memory>
#include <string>

// ---- 策略接口 ----
class RenderStrategy {
  public:
    virtual ~RenderStrategy() = default;
    virtual std::string render(const std::string& text) const = 0;
    virtual const char* name() const = 0;
};

// ---- 具体策略 ----
class PlainText : public RenderStrategy {
  public:
    std::string render(const std::string& text) const override {
        return text;
    }
    const char* name() const override { return "PlainText"; }
};

class UpperCase : public RenderStrategy {
  public:
    std::string render(const std::string& text) const override {
        std::string result = text;
        for (auto& c : result) {
            if (c >= 'a' && c <= 'z') c = c - 'a' + 'A';
        }
        return result;
    }
    const char* name() const override { return "UpperCase"; }
};

class Decorated : public RenderStrategy {
  public:
    std::string render(const std::string& text) const override {
        return "★ " + text + " ★";
    }
    const char* name() const override { return "Decorated"; }
};

// ---- 工厂方法 ----
enum class Style { Plain, Upper, Fancy };

std::unique_ptr<RenderStrategy> make_renderer(Style style) {
    switch (style) {
    case Style::Plain: return std::make_unique<PlainText>();
    case Style::Upper: return std::make_unique<UpperCase>();
    case Style::Fancy: return std::make_unique<Decorated>();
    }
    return std::make_unique<PlainText>();
}

// ---- 使用方（不关心具体策略） ----
void process(RenderStrategy& strategy, const std::string& input) {
    printf("  策略: %-10s → \"%s\"\n", strategy.name(),
           strategy.render(input).c_str());
}

int main() {
    printf("=== Strategy 设计模式 ===\n\n");

    std::string text = "Hello Container";

    printf("输入: \"%s\"\n\n", text.c_str());

    // 方式1: 工厂方法
    for (auto style : {Style::Plain, Style::Upper, Style::Fancy}) {
        auto renderer = make_renderer(style);
        process(*renderer, text);
    }

    printf("\n对比 if/else 方式:\n");
    printf("  if (style == Plain) ... else if (style == Upper) ...\n");
    printf("  → 每次新增策略都要修改函数体\n");
    printf("  → Strategy 模式只需新增一个类 + 工厂方法一行\n");

    printf("\n类比 ContainerLib:\n");
    printf("  IsolationLevel::None    → NoneStrategy    (fork+exec)\n");
    printf("  IsolationLevel::Partial → PartialStrategy (PID+Mount+Cgroup)\n");
    printf("  IsolationLevel::Full    → FullStrategy    (全隔离+seccomp+net)\n");

    return 0;
}
