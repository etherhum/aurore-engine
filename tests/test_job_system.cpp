#include <aurore/core/jobs/job_system.hpp>

#include <atomic>
#include <catch2/catch_test_macros.hpp>

using aurore::core::JobSystem;

TEST_CASE("JobSystem executes submitted jobs", "[jobs]") {
    JobSystem jobs(4);

    std::atomic<int> counter{0};
    constexpr int job_count = 100;

    for (int i = 0; i < job_count; ++i) {
        jobs.submit([&counter] { counter.fetch_add(1, std::memory_order_relaxed); });
    }

    jobs.wait_all();

    REQUIRE(counter.load() == job_count);
}

TEST_CASE("JobSystem wait_all can be called multiple times", "[jobs]") {
    JobSystem jobs(2);

    std::atomic<int> counter{0};
    jobs.submit([&counter] { counter.fetch_add(1, std::memory_order_relaxed); });
    jobs.wait_all();
    REQUIRE(counter.load() == 1);

    jobs.submit([&counter] { counter.fetch_add(1, std::memory_order_relaxed); });
    jobs.wait_all();
    REQUIRE(counter.load() == 2);
}

TEST_CASE("JobSystem reports its worker count", "[jobs]") {
    JobSystem jobs(3);
    REQUIRE(jobs.worker_count() == 3);
}
