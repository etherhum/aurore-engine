#include <catch2/catch_test_macros.hpp>
#include <vector>

#include "../engine/rhi/vulkan/src/vulkan_deletion_queue.hpp"

using namespace aurore::rhi;

TEST_CASE("DeferredDeletionQueue single entry eligibility timing", "[deletion_queue]") {
    SECTION("frames_to_wait = 1") {
        DeferredDeletionQueue queue(1);
        bool destroyed = false;
        queue.schedule([&destroyed]() { destroyed = true; });

        CHECK_FALSE(destroyed);
        queue.advance_frame_and_flush();
        CHECK(destroyed);
    }

    SECTION("frames_to_wait = 2") {
        DeferredDeletionQueue queue(2);
        bool destroyed = false;
        queue.schedule([&destroyed]() { destroyed = true; });

        CHECK_FALSE(destroyed);
        queue.advance_frame_and_flush();
        CHECK_FALSE(destroyed);
        queue.advance_frame_and_flush();
        CHECK(destroyed);
    }
}

TEST_CASE("DeferredDeletionQueue callback fires exactly once", "[deletion_queue]") {
    DeferredDeletionQueue queue(1);
    int call_count = 0;
    queue.schedule([&call_count]() { ++call_count; });

    queue.advance_frame_and_flush();
    CHECK(call_count == 1);

    // Further advances must not re-trigger the already-flushed entry.
    queue.advance_frame_and_flush();
    queue.advance_frame_and_flush();
    CHECK(call_count == 1);
}

TEST_CASE("DeferredDeletionQueue multiple entries resolve independently", "[deletion_queue]") {
    DeferredDeletionQueue queue(2);
    std::vector<int> fired;

    // Scheduled at frame 0 -> eligible at frame 2.
    queue.schedule([&fired]() { fired.push_back(1); });

    queue.advance_frame_and_flush(); // now at frame 1
    CHECK(fired.empty());

    // Scheduled at frame 1 -> eligible at frame 3.
    queue.schedule([&fired]() { fired.push_back(2); });

    queue.advance_frame_and_flush(); // now at frame 2: entry 1 eligible
    CHECK(fired == std::vector<int>{1});

    queue.advance_frame_and_flush(); // now at frame 3: entry 2 eligible
    CHECK(fired == std::vector<int>{1, 2});
}

TEST_CASE("DeferredDeletionQueue flush_all runs everything unconditionally", "[deletion_queue]") {
    DeferredDeletionQueue queue(10);
    int call_count = 0;
    queue.schedule([&call_count]() { ++call_count; });
    queue.schedule([&call_count]() { ++call_count; });
    queue.schedule([&call_count]() { ++call_count; });

    // None would be eligible for a long time via normal advancement.
    queue.advance_frame_and_flush();
    CHECK(call_count == 0);

    queue.flush_all();
    CHECK(call_count == 3);

    // flush_all must not re-run already-flushed entries, and must not
    // leave anything pending to double-fire on a later advance.
    queue.advance_frame_and_flush();
    CHECK(call_count == 3);
}

TEST_CASE("DeferredDeletionQueue schedule then flush_all before any advance", "[deletion_queue]") {
    DeferredDeletionQueue queue(2);
    bool destroyed = false;
    queue.schedule([&destroyed]() { destroyed = true; });

    CHECK_FALSE(destroyed);
    queue.flush_all();
    CHECK(destroyed);
}

TEST_CASE("DeferredDeletionQueue waits for the upload value as well as the frames",
          "[deletion_queue]") {
    DeferredDeletionQueue queue(2);
    bool destroyed = false;
    queue.schedule([&destroyed]() { destroyed = true; }, 7);
    queue.advance_frame_and_flush(7); // the upload has finished, the frames have not
    CHECK_FALSE(destroyed);
    queue.advance_frame_and_flush(6); // the frames have, the upload has not
    CHECK_FALSE(destroyed);
    queue.advance_frame_and_flush(6);
    CHECK_FALSE(destroyed);
    queue.advance_frame_and_flush(8);
    CHECK(destroyed);

    destroyed = false;
    queue.schedule([&destroyed]() { destroyed = true; }, 9);
    queue.flush_all();
    CHECK(destroyed);
}
