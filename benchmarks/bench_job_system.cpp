#include <aurore/core/jobs/job_system.hpp>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <numeric>
#include <thread>
#include <vector>

using Clock = std::chrono::steady_clock;

namespace {

constexpr std::size_t kArraySize = 50'000'000;
constexpr int kChunkCount = 8;

double sum_single_threaded(const std::vector<int>& data) {
    const auto start = Clock::now();
    volatile long long total = 0;
    for (int value : data) {
        total += value;
    }
    const std::chrono::duration<double, std::milli> elapsed = Clock::now() - start;
    return elapsed.count();
}

double sum_with_job_system(const std::vector<int>& data, aurore::core::jobs::Pool& jobs) {
    std::vector<long long> partial_sums(kChunkCount, 0);
    const std::size_t chunk_size = data.size() / kChunkCount;

    const auto start = Clock::now();

    for (int chunk = 0; chunk < kChunkCount; ++chunk) {
        jobs.submit([&data, &partial_sums, chunk, chunk_size] {
            const std::size_t begin = static_cast<std::size_t>(chunk) * chunk_size;
            const std::size_t end = begin + chunk_size;
            long long sum = 0;
            for (std::size_t i = begin; i < end; ++i) {
                sum += data[i];
            }
            partial_sums[static_cast<std::size_t>(chunk)] = sum;
        });
    }
    jobs.wait_all();

    const std::chrono::duration<double, std::milli> elapsed = Clock::now() - start;
    constexpr auto expected = static_cast<long long>(kArraySize) * (kArraySize - 1LL) / 2;
    if (std::accumulate(partial_sums.begin(), partial_sums.end(), 0LL) != expected) {
        std::fputs("Incorrect parallel sum\n", stderr);
        std::exit(EXIT_FAILURE);
    }
    return elapsed.count();
}

} // namespace

int main() {
    std::vector<int> data(kArraySize);
    std::iota(data.begin(), data.end(), 0);

    // Warm up (page faults, cache) before measuring.
    (void)sum_single_threaded(data);

    const double single_threaded_ms = sum_single_threaded(data);

    aurore::core::jobs::Pool jobs({.workers = std::thread::hardware_concurrency()});
    const double parallel_ms = sum_with_job_system(data, jobs);

    const double speedup = single_threaded_ms / parallel_ms;

    std::printf("Single-threaded: %.3f ms\n", single_threaded_ms);
    std::printf("JobSystem (%u workers, %d chunks): %.3f ms\n", jobs.worker_count(), kChunkCount,
                parallel_ms);
    std::printf("Speedup: %.2fx\n", speedup);

    return 0;
}
