#pragma once

#include <aurore/core/allocators/frame_allocator.hpp>

#include <cstdint>
#include <functional>
#include <memory>
#include <span>
#include <vector>

namespace aurore::core::jobs {

struct Settings {
    // Zero selects hardware concurrency minus the main thread (at least one worker).
    std::uint32_t workers = 0;
    std::size_t scratch_bytes_per_thread = 64 * 1024;
    // Called once per worker with its one-based index. Null selects the platform's own setup, the
    // quality of service class on macOS; a function replaces it.
    void (*on_worker_start)(std::uint32_t) noexcept = nullptr;
};

using Job = std::function<void()>;
// `background` is for long work nobody waits for this frame (an asset decode): workers run it after
// everything else, a thread waiting for other work never picks it up, and wait_all and run_frame do
// not wait for it. It must not use scratch().
enum class Affinity { any, main, background };

struct Node {
    Job work;
    // Indices into this graph. Only earlier nodes are valid, so cycles are impossible.
    std::vector<std::size_t> after;
    Affinity affinity = Affinity::any;
};

struct Frame {
    Job input;
    Job simulation;
    Job physics;
    Job transforms;
    Job render_prepare;
};

// Construct, drain and destroy on the main thread. Submit and help from that
// thread or a job on this pool. Callbacks must not throw. Keep captures alive
// through completion. Pin thread-affine work explicitly (including GPU calls).
class Pool {
    struct Impl;
    struct Task;

public:
    using Handle = std::shared_ptr<const Task>;

    explicit Pool(Settings settings = {});
    ~Pool();
    Pool(const Pool&) = delete;
    Pool& operator=(const Pool&) = delete;

    [[nodiscard]] std::uint32_t worker_count() const noexcept;
    Handle submit(Job work, Affinity affinity = Affinity::any);
    // Within a job, only wait for its descendants. The main thread must help
    // while workers depend on pinned work.
    void wait(const Handle& task);
    // Whether a task has run; wait() on it then returns at once.
    [[nodiscard]] static bool finished(const Handle& task) noexcept;
    // Every submitted task but the background ones, which end with wait() or the pool.
    void wait_all();

    // Synchronous. Each index in [0, count) is visited exactly once.
    void parallel_for(std::uint32_t count, const std::function<void(std::uint32_t)>& visit);
    // Synchronous. Invalid edges return false before any job starts.
    [[nodiscard]] bool run(std::span<const Node> graph);

    // Main thread only. Drains all but background work before recycling each thread's arena.
    void run_frame(const Frame& frame);
    // Only allocate on the calling thread. Storage expires at frame end.
    [[nodiscard]] FrameAllocator& scratch();

private:
    std::unique_ptr<Impl> impl_;
};

// Initialise on the main thread at engine startup, before any Play session.
[[nodiscard]] Pool& engine_pool();

} // namespace aurore::core::jobs
