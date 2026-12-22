#pragma once

#include <array>
#include <chrono>
#include <cstdint>
#include <deque>
#include <iterator>

// 这里是寄存器表、告警和曲线共用的定义，不依赖 Qt。
namespace Monitor {
constexpr int UnitId = 1;
constexpr int StartAddress = 0;
constexpr int RegisterCount = 10;
constexpr int WindowMs = 60'000;

enum class Level { Normal, Warning, High };
struct Channel {
    const char *name;
    const char *unit;
    int warning;
    int high;

    constexpr Level level(int value) const {
        if (value >= high) return Level::High;
        if (value >= warning) return Level::Warning;
        return Level::Normal;
    }
};

// 数组下标就是本次读取结果中的位置。其余 8 项只展示原始值。
inline constexpr Channel channels[] = {{"温度", "°C", 50, 70}, {"压力", "kPa", 500, 700}};
constexpr int ChannelCount = int(std::size(channels));
static_assert(ChannelCount <= RegisterCount);

inline std::int64_t tickMs()
{
    using namespace std::chrono;
    return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}

struct Sample {
    std::uint64_t session = 0;
    std::int64_t timestampMs = 0; // 用于显示本地时间
    std::int64_t tick = 0;        // 单调时钟，修改系统时间不会让曲线倒退
    std::array<std::uint16_t, RegisterCount> values{};
    Level level(int i) const { return channels[i].level(values[i]); }
};

// 手动点击和定时采集共用这个窗口。数据失效不填 0，下一点另起一段。
struct History {
    struct Point { Sample sample; bool start; };
    std::deque<Point> points;
    bool valid = false;

    void prune(std::int64_t now) {
        while (!points.empty() && points.front().sample.tick < now - WindowMs)
            points.pop_front();
    }
    void append(const Sample &s) {
        prune(s.tick);
        if (points.size() >= 4096) points.pop_front(); // 频繁手动点击时也限制内存
        points.push_back({s, !valid || points.empty()});
        valid = true;
    }
};

// 当前连接的连续超时次数和整轮故障的重连次数分开计算。
struct Recovery {
    static constexpr int TimeoutLimit = 3;
    static constexpr int RetryLimit = 3;
    static constexpr int RetryDelayMs = 3000;
    int timeouts = 0;
    int retries = 0;

    bool recordFailure(bool timeout) {
        timeouts = timeout ? timeouts + 1 : 0;
        return timeouts >= TimeoutLimit;
    }
    bool reserveRetry() {
        timeouts = 0;
        if (retries >= RetryLimit) return false;
        ++retries;
        return true;
    }
    void success() { timeouts = retries = 0; } // 仅收到有效数据时调用
};
} // namespace Monitor
