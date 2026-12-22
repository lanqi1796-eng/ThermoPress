// 无需 Qt、硬件或网络，可直接使用 C++17 编译。
#include "monitoring.h"
#include <iostream>

using namespace Monitor;
#define CHECK(expr) do { if (!(expr)) { \
    std::cerr << "FAIL line " << __LINE__ << ": " << #expr << '\n'; return 1; \
} } while (false)

int main()
{
    for (int i = 0; i < 2; ++i) {
        const int scale = i ? 10 : 1;
        CHECK(channels[i].level(50 * scale - 1) == Level::Normal);
        CHECK(channels[i].level(50 * scale) == Level::Warning);
        CHECK(channels[i].level(70 * scale - 1) == Level::Warning);
        CHECK(channels[i].level(70 * scale) == Level::High);
        CHECK(channels[i].level(65535) == Level::High);
    }
    Sample s;
    s.values = {51, 420};
    CHECK(s.level(0) == Level::Warning && s.level(1) == Level::Normal);

    History history;
    for (int i = 0; i <= 18000; ++i) { // 模拟每 100 ms 一条，持续半小时
        s.tick = i * 100;
        history.append(s);
        CHECK(history.points.size() <= 601);
    }
    CHECK(history.points.size() == 601);
    CHECK(history.points.front().sample.tick == s.tick - 60000);
    CHECK(!history.points.back().start);
    history.valid = false;
    s.tick += 3000;
    history.append(s);
    CHECK(history.points.back().start && history.points.size() == 572);
    s.tick += 100;
    history.append(s);
    CHECK(!history.points.back().start && history.valid);
    history.prune(s.tick + 60001);
    CHECK(history.points.empty());
    for (int i = 0; i < 5000; ++i) history.append(s);
    CHECK(history.points.size() == 4096);

    Recovery r;
    CHECK(!r.recordFailure(true) && !r.recordFailure(true));
    CHECK(!r.recordFailure(false) && r.timeouts == 0);
    for (int i = 1; i <= 3; ++i) {
        CHECK(!r.recordFailure(true) && !r.recordFailure(true));
        CHECK(r.recordFailure(true) && r.reserveRetry());
        CHECK(r.retries == i && r.timeouts == 0);
    }
    CHECK(!r.reserveRetry() && r.retries == 3);
    r.success();
    CHECK(!r.recordFailure(true));
    r.success();
    CHECK(r.timeouts == 0 && r.retries == 0 && r.reserveRetry());
    std::cout << "PASS thresholds, independent channels, 18001 samples, gaps, timeout and retry limits\n";
}
