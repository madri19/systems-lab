#include <chrono>
#include <cmath>
#include <iostream>
#include <string>
#include <vector>

#include "thread_pool.hpp"

double cpu_work(int n) {
    double result = 0.0;
    for (int i = 0; i < n; ++i)
        result += std::sqrt(static_cast<double>(i + 1));
    return result;
}

template <typename Fn>
long long time_ms(Fn&& fn) {
    auto t0 = std::chrono::high_resolution_clock::now();
    fn();
    auto t1 = std::chrono::high_resolution_clock::now();
    return std::chrono::duration_cast<std::chrono::milliseconds>(t1 - t0).count();
}

void demo_basic(ThreadPool& pool) {
    std::cout << "=== Demo 1: basic submit / get ===\n";
    auto f1 = pool.enqueue([] { return 6 * 7; });
    auto f2 = pool.enqueue([](int x, int y) { return x + y; }, 100, 23);
    auto f3 = pool.enqueue([] { return std::string("hello from thread pool"); });
    std::cout << "  6 * 7         = " << f1.get() << '\n';
    std::cout << "  100 + 23      = " << f2.get() << '\n';
    std::cout << "  string result = " << f3.get() << "\n\n";
}

void demo_benchmark(ThreadPool& pool) {
    std::cout << "=== Demo 2: parallel CPU benchmark ===\n";
    constexpr int kTasks    = 100;
    constexpr int kWorkSize = 10'000'000;

    // Parallel first — chip is cold, fairer measurement.
    std::vector<std::future<double>> futures;
    futures.reserve(kTasks);
    double parallel_total = 0.0;

    long long parallel_ms = time_ms([&] {
        for (int i = 0; i < kTasks; ++i)
            futures.push_back(pool.enqueue(cpu_work, kWorkSize));
        for (auto& f : futures)
            parallel_total += f.get();  // accumulate so results aren't optimized away
    });

    // Serial — accumulate into a variable so the optimizer can't elide the work.
    double serial_total = 0.0;
    long long serial_ms = time_ms([&] {
        for (int i = 0; i < kTasks; ++i)
            serial_total += cpu_work(kWorkSize);
    });

    std::cout << "  tasks         : " << kTasks << " x " << kWorkSize / 1'000'000 << "M sqrt ops\n";
    std::cout << "  workers       : " << pool.size() << '\n';
    std::cout << "  parallel time : " << parallel_ms << " ms  (checksum=" << parallel_total << ")\n";
    std::cout << "  serial time   : " << serial_ms   << " ms  (checksum=" << serial_total   << ")\n";
    if (parallel_ms > 0)
        std::cout << "  speedup       : " << (double)serial_ms / parallel_ms << "x\n";
    std::cout << '\n';
}

void demo_exceptions(ThreadPool& pool) {
    std::cout << "=== Demo 3: exception propagation ===\n";
    auto bad = pool.enqueue([]() -> int {
        throw std::runtime_error("task intentionally failed");
        return 0;
    });
    try {
        bad.get();
    } catch (const std::exception& e) {
        std::cout << "  caught: " << e.what() << '\n';
    }
    std::cout << '\n';
}

void demo_flood(ThreadPool& pool) {
    std::cout << "=== Demo 4: 10 000 small tasks ===\n";
    constexpr int kN = 10'000;
    std::vector<std::future<int>> futures;
    futures.reserve(kN);
    long long ms = time_ms([&] {
        for (int i = 0; i < kN; ++i)
            futures.push_back(pool.enqueue([i] { return i * i; }));
        for (auto& f : futures) f.get();
    });
    long long expected = 0;
    for (int i = 0; i < kN; ++i) expected += (long long)i * i;
    std::cout << "  completed " << kN << " tasks in " << ms << " ms\n";
    std::cout << "  expected sum = " << expected << "\n\n";
}

int main() {
    const std::size_t hw = std::thread::hardware_concurrency();
    std::cout << "Hardware concurrency: " << hw << " logical cores\n\n";
    ThreadPool pool(hw);
    demo_basic(pool);
    demo_benchmark(pool);
    demo_exceptions(pool);
    demo_flood(pool);
    std::cout << "All demos complete.\n";
    return 0;
}
