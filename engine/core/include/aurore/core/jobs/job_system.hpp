#pragma once

#include <condition_variable>
#include <cstddef>
#include <functional>
#include <mutex>
#include <queue>
#include <thread>
#include <vector>

namespace aurore::core {

// Job system v0: a fixed-size worker thread pool with a plain FIFO task
// queue. No dependency graph, no priorities, no work-stealing.
//
// This scope was an explicit human decision (spec 0001-platform-layer,
// Q1): a task-graph/work-stealing design is deliberately deferred to a
// dedicated ADR once real Phase 3+ workloads exist to validate it against.
class JobSystem {
public:
    using Job = std::function<void()>;

    // Spawns `thread_count` worker threads (defaults to the number of
    // hardware threads, minimum 1).
    explicit JobSystem(std::size_t thread_count = 0);

    JobSystem(const JobSystem&) = delete;
    JobSystem& operator=(const JobSystem&) = delete;

    // Signals shutdown and joins all worker threads.
    ~JobSystem();

    // Enqueues a job for execution on a worker thread. May be called from
    // any thread, including from within a running job.
    void submit(Job job);

    // Blocks the calling thread until all previously submitted jobs have
    // completed (the queue is empty and no worker is mid-job).
    void wait_all();

    [[nodiscard]] std::size_t worker_count() const noexcept {
        return workers_.size();
    }

private:
    void worker_loop();

    std::vector<std::thread> workers_;
    std::queue<Job> queue_;
    std::mutex mutex_;
    std::condition_variable queue_cv_;
    std::condition_variable idle_cv_;
    std::size_t in_flight_ = 0;
    bool stopping_ = false;
};

} // namespace aurore::core
