#include <aurore/core/jobs/job_system.hpp>

#include <array>
#include <atomic>
#include <catch2/catch_test_macros.hpp>
#include <latch>
#include <thread>
#include <vector>

#ifdef __APPLE__
#include <pthread/qos.h>
#endif

using namespace aurore::core::jobs;

TEST_CASE("Job pool drains discarded handles and pinned descendants on shutdown", "[jobs]") {
    const auto main = std::this_thread::get_id();
    std::atomic<int> completed{};
    static std::atomic<int> starts{};
    starts = 0;
    {
        Pool pool({.workers = 3, .on_worker_start = [](std::uint32_t) noexcept { ++starts; }});
        REQUIRE(pool.worker_count() == 3);
        for (int i = 0; i < 1000; ++i) {
            pool.submit([&] {
                pool.submit(
                    [&] {
                        if (std::this_thread::get_id() == main) {
                            ++completed;
                        }
                    },
                    Affinity::main);
            });
        }
    }
    REQUIRE(completed.load() == 1000);
    REQUIRE(starts.load() == 3);
}

TEST_CASE("One worker helps nested waits and parallel ranges", "[jobs]") {
    Pool pool({.workers = 1});
    std::array<std::atomic<int>, 257> counts{};
    for (int i = 0; i < 32; ++i) {
        pool.wait(pool.submit([&] {
            pool.wait(
                pool.submit([&] { pool.parallel_for(257, [&](auto index) { ++counts[index]; }); }));
        }));
        pool.wait_all();
    }
    pool.parallel_for(0, [&](auto) { ++counts[0]; });
    for (auto& count : counts) {
        REQUIRE(count.load() == 32);
    }
}

TEST_CASE("Job graph joins both branches and rejects forward edges before launch", "[jobs]") {
    Pool pool({.workers = 2});
    const auto main = std::this_thread::get_id();
    int seed = 0;
    int a = 0;
    int b = 0;
    int sum = 0;
    std::array graph{
        Node{[&] { ++seed; }, {}},
        Node{[&] { a = seed; }, {0}},
        Node{[&] { b = seed * 2; }, {0}},
        Node{[&] {
                 if (std::this_thread::get_id() == main) {
                     sum = a + b;
                 }
             },
             {1, 2},
             Affinity::main},
    };
    for (int i = 1; i <= 100; ++i) {
        REQUIRE(pool.run(graph));
        REQUIRE(sum == 3 * i);
    }
    graph[2].after = {3};
    REQUIRE_FALSE(pool.run(graph));
    REQUIRE(seed == 100);
}

TEST_CASE("A job that joins others on any thread sees everything they wrote", "[jobs]") {
    // Plain memory on purpose: ThreadSanitizer checks the ordering on systems that have it.
    struct alignas(256) Cell {
        int value = 0;
    };
    Pool pool({.workers = 3});
    std::array<Cell, 8> cells{};
    std::vector<Node> graph;
    std::vector<std::size_t> all;
    graph.reserve(cells.size() + 1);
    all.reserve(cells.size());
    int round = 0;
    int stale = 0;
    int joins = 0;
    for (std::size_t i = 0; i < cells.size(); ++i) {
        graph.push_back(Node{[&, i] { cells[i].value = round; }, {}});
        all.push_back(i);
    }
    graph.push_back(Node{[&] {
                             ++joins;
                             for (const auto& cell : cells) {
                                 stale += cell.value == round ? 0 : 1;
                             }
                         },
                         all});
    for (round = 1; round <= 2000; ++round) {
        REQUIRE(pool.run(graph));
    }
    CHECK(joins == 2000);
    CHECK(stale == 0);
}

TEST_CASE("Frame phases run in order and recycle per-thread scratch", "[jobs]") {
    Pool pool({.workers = 1, .scratch_bytes_per_thread = 128});
    const auto main = std::this_thread::get_id();
    std::vector<int> order;
    bool valid = true;
    const Frame frame{
        [&] {
            valid = valid && std::this_thread::get_id() == main && pool.scratch().used() == 0 &&
                    pool.scratch().allocate(128, 1) != nullptr;
            order.push_back(1);
        },
        [&] { order.push_back(2); }, [&] { order.push_back(3); }, [&] { order.push_back(4); },
        [&] {
            valid = valid && std::this_thread::get_id() == main && pool.scratch().used() == 128;
            order.push_back(5);
        }};
    for (int i = 0; i < 10; ++i) {
        order.clear();
        pool.run_frame(frame);
        REQUIRE(order == std::vector<int>{1, 2, 3, 4, 5});
        REQUIRE(valid);
        REQUIRE(pool.scratch().used() == 0);
    }
}

TEST_CASE("A worker waits for pinned work while main helps and keeps separate scratch", "[jobs]") {
    Pool pool({.workers = 1});
    std::latch started(1);
    auto* primary = &pool.scratch();
    const auto main = std::this_thread::get_id();
    bool separate = false;
    bool pinned = false;
    auto parent = pool.submit([&] {
        separate = &pool.scratch() != primary;
        started.count_down();
        pool.wait(
            pool.submit([&] { pinned = std::this_thread::get_id() == main; }, Affinity::main));
    });
    started.wait();
    pool.wait(parent);
    REQUIRE(separate);
    REQUIRE(pinned);
}

TEST_CASE("Explicit joins release captures without draining unrelated work", "[jobs]") {
    Pool pool({.workers = 1});
    auto data = std::make_shared<int>(0);
    std::weak_ptr<int> lifetime = data;
    auto task = pool.submit([data] { ++*data; });
    data.reset();
    pool.wait(task);
    task.reset();
    REQUIRE(lifetime.expired());
}

TEST_CASE("Background jobs never run on a thread waiting for other work or hold a frame",
          "[jobs]") {
    std::atomic<bool> release = false;
    std::atomic<bool> ran_on_main = false;
    std::atomic<int> background = 0;
    std::atomic<int> foreground = 0;
    const auto main = std::this_thread::get_id();
    {
        Pool pool({.workers = 2});
        std::vector<Pool::Handle> slow;
        slow.reserve(8);
        for (int i = 0; i < 8; ++i) {
            slow.push_back(pool.submit(
                [&, i] {
                    while (i == 0 && !release) {
                        std::this_thread::yield();
                    }
                    if (std::this_thread::get_id() == main) {
                        ran_on_main = true;
                    }
                    ++background;
                },
                Affinity::background));
        }
        for (int i = 0; i < 64; ++i) {
            pool.submit([&] { ++foreground; });
        }
        pool.wait_all(); // the first background job is still held
        CHECK(foreground == 64);
        CHECK(background < 8);
        CHECK_FALSE(Pool::finished(slow[0]));
        pool.parallel_for(64, [&](auto) { ++foreground; });
        CHECK_FALSE(ran_on_main);
        release = true;
        pool.wait(slow[0]);
        CHECK(Pool::finished(slow[0]));
        // The pool's end joins the others.
    }
    CHECK(background == 8);
}

TEST_CASE("Every thread of a full pool keeps its own scratch through nested ranges", "[jobs]") {
    // The size of the engine pool, so all its workers allocate at once.
    constexpr std::uint32_t kOuter = 64;
    constexpr std::uint32_t kInner = 32;
    // One thread may happen to do all the work.
    Pool pool({.scratch_bytes_per_thread = kOuter * kInner * sizeof(std::uint32_t)});
    std::atomic<int> wrong{};
    const auto fill = [&](std::uint32_t outer) {
        pool.parallel_for(kInner, [&, outer](std::uint32_t inner) {
            auto* value = static_cast<std::uint32_t*>(
                pool.scratch().allocate(sizeof(std::uint32_t), alignof(std::uint32_t)));
            if (value == nullptr) {
                ++wrong;
                return;
            }
            const std::uint32_t expected = (outer * kInner) + inner;
            *value = expected;
            std::this_thread::yield();
            if (*value != expected) {
                ++wrong;
            }
        });
    };
    const Frame frame{[] {}, [&] { pool.parallel_for(kOuter, fill); }, [] {}, [] {}, [] {}};
    for (int i = 0; i < 100; ++i) {
        pool.run_frame(frame);
        REQUIRE(pool.scratch().used() == 0);
    }
    REQUIRE(wrong.load() == 0);
}

#ifdef __APPLE__
TEST_CASE("Workers ask macOS for the class of work the user waits on", "[jobs]") {
    const auto caller = qos_class_self();
    const auto worker_class = [](Pool& pool) {
        std::latch done(1);
        qos_class_t observed = QOS_CLASS_UNSPECIFIED;
        pool.submit([&] {
            observed = qos_class_self();
            done.count_down();
        });
        done.wait(); // without helping, so a worker runs the job
        pool.wait_all();
        return observed;
    };
    Pool pool({.workers = 2});
    CHECK(worker_class(pool) == QOS_CLASS_USER_INITIATED);
    CHECK(worker_class(engine_pool()) == QOS_CLASS_USER_INITIATED);
    Pool custom({.workers = 1, .on_worker_start = [](std::uint32_t) noexcept {}});
    CHECK(worker_class(custom) != QOS_CLASS_USER_INITIATED);
    CHECK(qos_class_self() == caller); // the creating thread is left alone
}
#endif
