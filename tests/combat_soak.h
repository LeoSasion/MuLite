#pragma once
// Linux headless tests. Set MU_COMBAT_ROUNDS to repeat in the same process.
// Times cover one complete duel or one revival with both auto-walk requests.
// MU_COMBAT_INTERVAL_MS optionally pauses between events. Only elapsed_s
// includes these pauses. Per-event CPU and wall times exclude the pause,
// setup, CSV output and RSS collection. No network or graphics required.
#ifdef NDEBUG
#error Combat replay requires assertions
#endif
#include <algorithm>
#include <array>
#include <cassert>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <thread>
#include <unistd.h>

class CombatSoak {
    using Clock = std::chrono::steady_clock;
    const char* name;
    const int perRound;
    std::array<long long, 1024> wall{}, cpu{};
    Clock::time_point start{}, before{};
    std::clock_t process{};
    long long samples = 0;
    bool enabled = false;
    int count = 0;
    std::chrono::milliseconds interval{0};

    void report()
    {
        std::sort(wall.begin(), wall.begin() + count);
        std::sort(cpu.begin(), cpu.begin() + count);
        long vm, resident;
        FILE* file = std::fopen("/proc/self/statm", "r");
        if (!file || std::fscanf(file, "%ld %ld", &vm, &resident) != 2) {
            std::perror("/proc/self/statm");
            std::exit(2);
        }
        std::fclose(file);
        const auto rss = resident * sysconf(_SC_PAGESIZE) / 1024;
        auto percentile = [&](int p) { return (count * p + 99) / 100 - 1; };
        auto over = [&](const auto& values, long long us) {
            return int(values.begin() + count - std::upper_bound(values.begin(), values.begin() + count, us));
        };
        std::printf("%s,%lld,%.3f,%d,%ld,%lld,%lld,%lld,%lld,%d,%d,%lld,%lld,%lld,%d\n",
                    name, samples, std::chrono::duration<double>(Clock::now() - start).count(),
                    count, rss, wall[percentile(50)], wall[percentile(95)], wall[percentile(99)],
                    wall[count - 1], over(wall, 40000), over(wall, 50000),
                    cpu[percentile(50)], cpu[percentile(99)], cpu[count - 1], over(cpu, 40000));
        std::fflush(stdout);
        count = 0;
    }

public:
    int rounds = 1;

    CombatSoak(const char* label, int events) : name(label), perRound(events)
    {
        const char* value = std::getenv("MU_COMBAT_ROUNDS");
        if (!value) return;
        char* end;
        long n = std::strtol(value, &end, 10);
        if (*end || n < 1 || n > 10000000) {
            std::fputs("MU_COMBAT_ROUNDS must be 1..10000000\n", stderr);
            std::exit(2);
        }
        rounds = int(n);
        if (const char* delay = std::getenv("MU_COMBAT_INTERVAL_MS")) {
            const long ms = std::strtol(delay, &end, 10);
            if (end == delay || *end || ms < 0 || ms > 60000) {
                std::fputs("MU_COMBAT_INTERVAL_MS must be 0..60000\n", stderr);
                std::exit(2);
            }
            interval = std::chrono::milliseconds(ms);
        }
        enabled = true;
        std::puts("event,samples,elapsed_s,window,rss_kib,p50_us,p95_us,p99_us,max_us,"
                  "over_40ms,over_50ms,cpu_p50_us,cpu_p99_us,cpu_max_us,cpu_over_40ms");
        start = Clock::now();
    }

    void begin()
    {
        if (!enabled) return;
        if (samples && interval.count()) std::this_thread::sleep_for(interval);
        process = std::clock();
        before = Clock::now();
    }

    void end()
    {
        ++samples;
        if (!enabled) return;
        wall[count] = std::chrono::duration_cast<std::chrono::microseconds>(Clock::now() - before).count();
        cpu[count] = (std::clock() - process) * 1000000LL / CLOCKS_PER_SEC;
        if (++count == int(wall.size())) report();
    }

    void finish()
    {
        assert(samples == 1LL * rounds * perRound);
        if (count) report();
    }
};
