// Benchmark for spec 0001-platform-layer, R6 acceptance criteria: measures
// whether JobSystem parallelism actually helps versus doing the same work
// single-threaded, and records a baseline (see AGENTS.md performance
// rules: never accept "this should be faster" without a measurement).
//
// Not a Catch2 test (this is a standalone timing measurement, not a
// pass/fail correctness test) - run manually via the
// aurore_bench_job_system executable and commit the resulting
// docs/performance/job-system-baseline.json when the numbers change
// meaningfully.

#include <aurore/core/jobs/job_system.hpp>

#include <chrono>
#include <cstdio>
#include <fstream>
#include <numeric>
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

double sum_with_job_system(const std::vector<int>& data, aurore::core::JobSystem& jobs) {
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
    return elapsed.count();
}

} // namespace

int main() {
    std::vector<int> data(kArraySize);
    std::iota(data.begin(), data.end(), 0);

    // Warm up (page faults, cache) before measuring.
    (void)sum_single_threaded(data);

    const double single_threaded_ms = sum_single_threaded(data);

    aurore::core::JobSystem jobs;
    const double parallel_ms = sum_with_job_system(data, jobs);

    const double speedup = single_threaded_ms / parallel_ms;

    std::printf("Single-threaded: %.3f ms\n", single_threaded_ms);
    std::printf("JobSystem (%zu workers, %d chunks): %.3f ms\n", jobs.worker_count(), kChunkCount,
                parallel_ms);
    std::printf("Speedup: %.2fx\n", speedup);

    std::ofstream out("docs/performance/job-system-baseline.json");
    out << "{\n"
        << "  \"benchmark\": \"job_system_array_sum\",\n"
        << "  \"array_size\": " << kArraySize << ",\n"
        << "  \"chunk_count\": " << kChunkCount << ",\n"
        << "  \"worker_count\": " << jobs.worker_count() << ",\n"
        << "  \"single_threaded_ms\": " << single_threaded_ms << ",\n"
        << "  \"parallel_ms\": " << parallel_ms << ",\n"
        << "  \"speedup\": " << speedup << "\n"
        << "}\n";

    return 0;
}
