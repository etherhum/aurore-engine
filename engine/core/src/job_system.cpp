#include <aurore/core/jobs/job_system.hpp>

#include <algorithm>
#include <array>
#include <deque>
#include <enkiTS/TaskScheduler.h>
#include <mutex>
#include <thread>
#include <unordered_set>
#include <utility>
#include <variant>

namespace aurore::core::jobs {

namespace {
// What a thread may run while it waits: everything but background work, which could hold it for
// many milliseconds.
constexpr enki::TaskPriority kHelpDownTo = enki::TASK_PRIORITY_MED;
} // namespace

struct Pool::Task {
    std::variant<enki::TaskSet, enki::LambdaPinnedTask> body;

    Task(Job work, Affinity affinity) {
        if (affinity == Affinity::main) {
            body.emplace<enki::LambdaPinnedTask>(std::move(work));
        } else {
            body.emplace<enki::TaskSet>(
                [job = std::move(work)](enki::TaskSetPartition, std::uint32_t) { job(); });
            if (affinity == Affinity::background) {
                std::get<enki::TaskSet>(body).m_Priority = enki::TASK_PRIORITY_LOW;
            }
        }
    }

    const enki::ICompletable* completion() const {
        return std::visit([](const auto& task) -> const enki::ICompletable* { return &task; },
                          body);
    }

    void enqueue(enki::TaskScheduler& scheduler) {
        if (auto* task = std::get_if<enki::TaskSet>(&body)) {
            scheduler.AddTaskSetToPipe(task);
        } else {
            scheduler.AddPinnedTask(&std::get<enki::LambdaPinnedTask>(body));
        }
    }
};

struct Pool::Impl {
    std::vector<FrameAllocator> scratch;
    std::mutex mutex;
    std::unordered_set<Handle> pending;
    std::unordered_set<Handle> background;
    enki::TaskScheduler scheduler;

    explicit Impl(Settings settings) {
        enki::TaskSchedulerConfig config;
        config.numTaskThreadsToCreate = settings.workers == 0
                                            ? std::max(2U, std::thread::hardware_concurrency()) - 1
                                            : settings.workers;
        config.profilerCallbacks.threadStart = settings.on_worker_start;
        for (std::uint32_t i = 0; i <= config.numTaskThreadsToCreate; ++i) {
            scratch.emplace_back(settings.scratch_bytes_per_thread);
        }
        scheduler.Initialize(config);
    }
};

Pool::Pool(Settings settings) : impl_(std::make_unique<Impl>(settings)) {}

Pool::~Pool() {
    wait_all();
    for (const auto& task : impl_->background) {
        impl_->scheduler.WaitforTask(task->completion(), kHelpDownTo);
    }
    impl_->scheduler.WaitforAllAndShutdown();
}

std::uint32_t Pool::worker_count() const noexcept {
    return impl_->scheduler.GetNumTaskThreads() - 1;
}

Pool::Handle Pool::submit(Job work, Affinity affinity) {
    auto task = std::make_shared<Task>(std::move(work), affinity);
    // A fresh enkiTS task looks complete until enqueued. Publish only after
    // enqueue, with the local handle keeping the task alive during submission.
    task->enqueue(impl_->scheduler);
    try {
        std::lock_guard lock(impl_->mutex);
        (affinity == Affinity::background ? impl_->background : impl_->pending).insert(task);
    } catch (...) {
        impl_->scheduler.WaitforTask(task->completion(), kHelpDownTo);
        throw;
    }
    return task;
}

void Pool::wait(const Handle& task) {
    impl_->scheduler.WaitforTask(task->completion(), kHelpDownTo);
    // An explicitly joined task no longer needs the pool's lifetime guard.
    const std::lock_guard lock(impl_->mutex);
    impl_->pending.erase(task);
    impl_->background.erase(task);
}

bool Pool::finished(const Handle& task) noexcept {
    return task->completion()->GetIsComplete();
}

void Pool::wait_all() {
    // enkiTS borrows tasks. Join each batch explicitly, including any pinned
    // children queued while waiting. Never hold the lock while helping.
    std::unordered_set<Handle> batch;
    for (;;) {
        {
            std::lock_guard lock(impl_->mutex);
            if (impl_->pending.empty()) {
                return;
            }
            batch.swap(impl_->pending);
        }
        for (const auto& task : batch) {
            impl_->scheduler.WaitforTask(task->completion(), kHelpDownTo);
        }
        batch.clear();
    }
}

void Pool::parallel_for(std::uint32_t count, const std::function<void(std::uint32_t)>& visit) {
    if (count == 0) {
        return;
    }
    enki::TaskSet task(count, [&visit](enki::TaskSetPartition range, std::uint32_t) {
        for (auto i = range.start; i < range.end; ++i) {
            visit(i);
        }
    });
    impl_->scheduler.AddTaskSetToPipe(&task);
    impl_->scheduler.WaitforTask(&task, kHelpDownTo);
}

bool Pool::run(std::span<const Node> graph) {
    // One entry point lets enkiTS initialise every dependency counter before
    // any root runs. Keep edges alive until all sinks have completed.
    enki::TaskSet start([](enki::TaskSetPartition, std::uint32_t) {});
    std::vector<std::unique_ptr<Task>> tasks;
    std::deque<enki::Dependency> edges;
    for (const auto& node : graph) {
        if (std::ranges::any_of(node.after, [&](auto index) { return index >= tasks.size(); })) {
            return false;
        }
        tasks.push_back(std::make_unique<Task>(node.work, node.affinity));
        auto* target =
            std::visit([](auto& body) -> enki::ICompletable* { return &body; }, tasks.back()->body);
        if (node.after.empty()) {
            edges.emplace_back(&start, target);
        }
        for (auto index : node.after) {
            edges.emplace_back(tasks[index]->completion(), target);
        }
    }
    impl_->scheduler.AddTaskSetToPipe(&start);
    impl_->scheduler.WaitforTask(&start, kHelpDownTo);
    for (const auto& task : tasks) {
        impl_->scheduler.WaitforTask(task->completion(), kHelpDownTo);
    }
    return true;
}

void Pool::run_frame(const Frame& frame) {
    const std::array phases{
        Node{frame.input, {}, Affinity::main},
        Node{frame.simulation, {0}},
        Node{frame.physics, {1}},
        Node{frame.transforms, {2}},
        Node{frame.render_prepare, {3}, Affinity::main},
    };
    (void)run(phases);
    wait_all();
    for (auto& arena : impl_->scratch) {
        arena.reset();
    }
}

FrameAllocator& Pool::scratch() {
    return impl_->scratch[impl_->scheduler.GetThreadNum()];
}

Pool& engine_pool() {
    static Pool pool;
    return pool;
}

} // namespace aurore::core::jobs
