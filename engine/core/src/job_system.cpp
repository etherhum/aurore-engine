#include <aurore/core/jobs/job_system.hpp>

#include <algorithm>

namespace aurore::core {

JobSystem::JobSystem(std::size_t thread_count) {
    if (thread_count == 0) {
        thread_count = std::max<std::size_t>(1, std::thread::hardware_concurrency());
    }

    workers_.reserve(thread_count);
    for (std::size_t i = 0; i < thread_count; ++i) {
        workers_.emplace_back([this] { worker_loop(); });
    }
}

JobSystem::~JobSystem() {
    {
        std::lock_guard lock(mutex_);
        stopping_ = true;
    }
    queue_cv_.notify_all();

    for (auto& worker : workers_) {
        if (worker.joinable()) {
            worker.join();
        }
    }
}

void JobSystem::submit(Job job) {
    {
        std::lock_guard lock(mutex_);
        queue_.push(std::move(job));
        ++in_flight_;
    }
    queue_cv_.notify_one();
}

void JobSystem::wait_all() {
    std::unique_lock lock(mutex_);
    idle_cv_.wait(lock, [this] { return in_flight_ == 0; });
}

void JobSystem::worker_loop() {
    for (;;) {
        Job job;
        {
            std::unique_lock lock(mutex_);
            queue_cv_.wait(lock, [this] { return stopping_ || !queue_.empty(); });

            if (stopping_ && queue_.empty()) {
                return;
            }

            job = std::move(queue_.front());
            queue_.pop();
        }

        job();

        {
            std::lock_guard lock(mutex_);
            --in_flight_;
            if (in_flight_ == 0) {
                idle_cv_.notify_all();
            }
        }
    }
}

} // namespace aurore::core
