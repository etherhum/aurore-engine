#include <aurore/assets/asset_id.hpp>
#include <aurore/assets/asset_metadata.hpp>

#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <optional>
#include <vector>

#include "../editor/preview_state.hpp"

using aurore::assets::AssetId;
using aurore::assets::AssetKind;
using aurore::editor::NextPreview;
using aurore::editor::PreviewKey;
using aurore::editor::PreviewState;
using aurore::editor::ThumbnailState;

namespace {

PreviewKey key_of(AssetId id, AssetKind kind = AssetKind::Material) {
    return PreviewKey{.id = id, .kind = kind};
}

bool keep_all(AssetId) {
    return true;
}

// A frame as the owner runs it: begin, the lookups, the render (when one is picked and rendered),
// finish. Returns the picked preview.
std::optional<NextPreview> run_frame(PreviewState& state, std::uint64_t revision,
                                     const std::vector<PreviewKey>& visible, bool submitted,
                                     bool render = true) {
    state.begin_frame(revision, keep_all, {});
    for (const PreviewKey& key : visible) {
        state.cache().touch(key);
    }
    const std::optional<NextPreview> next = state.next_preview();
    if (next && render && submitted) {
        state.complete(*next);
    }
    state.finish_frame(submitted);
    return next;
}

} // namespace

TEST_CASE("a retired descriptor set is released after exactly two submitted frames",
          "[editor][preview][lifetime]") {
    PreviewState state;
    state.retire(11);
    CHECK(state.take_releasable(false).empty()); // not before a frame was submitted after it

    state.finish_frame(true);
    CHECK(state.take_releasable(false).empty()); // one frame may still sample it
    state.finish_frame(true);
    const std::vector<std::uintptr_t> released = state.take_releasable(false);
    REQUIRE(released.size() == 1);
    CHECK(released.front() == 11);
    CHECK(state.retired_count() == 0);
    CHECK(state.take_releasable(false).empty()); // released once, not again
}

TEST_CASE("frames the device did not submit never count toward the release",
          "[editor][preview][lifetime]") {
    PreviewState state;
    state.retire(5);
    state.finish_frame(false);
    state.finish_frame(false);
    state.finish_frame(false);
    CHECK(state.submitted_frames() == 0);
    CHECK(state.take_releasable(false).empty());

    state.finish_frame(true);
    CHECK(state.take_releasable(false).empty());
    state.finish_frame(false); // still not a submitted frame
    CHECK(state.take_releasable(false).empty());
    state.finish_frame(true);
    CHECK(state.take_releasable(false).size() == 1);
}

TEST_CASE("each retired set counts its own two frames, and teardown releases all of them",
          "[editor][preview][lifetime]") {
    PreviewState state;
    state.retire(1);
    state.finish_frame(true);
    state.retire(2); // retired one submitted frame later
    state.finish_frame(true);

    const std::vector<std::uintptr_t> first = state.take_releasable(false);
    REQUIRE(first.size() == 1);
    CHECK(first.front() == 1);
    CHECK(state.retired_count() == 1);

    state.retire(3);
    const std::vector<std::uintptr_t> everything = state.take_releasable(true);
    CHECK(everything.size() == 2); // the destructor releases what is left, after waiting
    CHECK(state.retired_count() == 0);
}

TEST_CASE("nothing starts after a frame that was not submitted", "[editor][preview][budget]") {
    PreviewState state;
    const AssetId id = AssetId::generate();
    const PreviewKey key = key_of(id);

    REQUIRE(run_frame(state, 1, {key}, true, false).has_value()); // pending, picked, not rendered
    run_frame(state, 1, {key}, false, false);                     // the frame was skipped
    CHECK_FALSE(run_frame(state, 1, {key}, true, false).has_value());
    // The next frame, after a submitted one, picks it again.
    const std::optional<NextPreview> again = run_frame(state, 1, {key}, true, false);
    REQUIRE(again.has_value());
    CHECK(again->key == key);
}

TEST_CASE("the pane renders before any thumbnail and one preview is picked per frame",
          "[editor][preview][budget]") {
    PreviewState state;
    const AssetId a = AssetId::generate();
    const AssetId b = AssetId::generate();
    const AssetId selected = AssetId::generate();

    state.begin_frame(1, keep_all, {});
    state.cache().touch(key_of(a));
    state.cache().touch(key_of(b));
    state.select_pane(key_of(selected));

    const std::optional<NextPreview> first = state.next_preview();
    REQUIRE(first.has_value());
    CHECK(first->is_pane);
    CHECK(first->key == key_of(selected));
    state.complete(*first);

    const std::optional<NextPreview> second = state.next_preview();
    REQUIRE(second.has_value());
    CHECK_FALSE(second->is_pane);
    CHECK(second->key == key_of(a)); // the oldest visible thumbnail
    state.complete(*second);
    CHECK(state.next_preview()->key == key_of(b));
}

TEST_CASE("a preview shows only after a submitted frame completes it", "[editor][preview][state]") {
    PreviewState state;
    const PreviewKey key = key_of(AssetId::generate());
    state.begin_frame(1, keep_all, {});
    CHECK(state.cache().touch(key).state == ThumbnailState::Pending);

    const std::optional<NextPreview> next = state.next_preview();
    REQUIRE(next.has_value());
    // The owner completes only a preview recorded in a submitted frame: not completed -> still
    // pending.
    state.begin_frame(1, keep_all, {});
    CHECK(state.cache().touch(key).state == ThumbnailState::Pending);

    state.complete(*next);
    state.begin_frame(1, keep_all, {});
    CHECK(state.cache().touch(key).state == ThumbnailState::Ready);
}

TEST_CASE("a new pane key starts pending and the same key keeps its state",
          "[editor][preview][state]") {
    PreviewState state;
    const PreviewKey key = key_of(AssetId::generate());
    state.select_pane(key);
    state.complete(*state.next_preview());
    REQUIRE(state.pane().state == ThumbnailState::Ready);

    state.select_pane(key);
    CHECK(state.pane().state == ThumbnailState::Ready);
    state.select_pane(key_of(AssetId::generate()));
    CHECK(state.pane().state == ThumbnailState::Pending);
    state.select_pane(std::nullopt);
    CHECK_FALSE(state.pane().key.has_value());
    CHECK_FALSE(state.next_preview().has_value());
}

TEST_CASE("a catalog change drops what left it and retries what failed",
          "[editor][preview][catalog]") {
    PreviewState state;
    const AssetId kept = AssetId::generate();
    const AssetId gone = AssetId::generate();
    const AssetId broken = AssetId::generate();

    state.begin_frame(1, keep_all, {});
    for (const AssetId id : {kept, gone, broken}) {
        state.cache().touch(key_of(id));
    }
    state.complete(NextPreview{.key = key_of(kept), .is_pane = false, .slot = 0});
    state.complete(NextPreview{.key = key_of(gone), .is_pane = false, .slot = 0});
    state.fail(NextPreview{.key = key_of(broken), .is_pane = false, .slot = 0});
    state.select_pane(key_of(gone));
    state.fail(NextPreview{.key = key_of(gone), .is_pane = true, .slot = 0});

    SECTION("an unchanged revision changes nothing") {
        state.begin_frame(1, [&](AssetId id) { return id != gone; }, {});
        CHECK(state.cache().touch(key_of(gone)).state == ThumbnailState::Ready);
        CHECK(state.cache().touch(key_of(broken)).state == ThumbnailState::Failed);
        CHECK(state.pane().key == key_of(gone));
        CHECK(state.pane().state == ThumbnailState::Failed);
    }

    SECTION("a new revision removes the vanished asset and its pane and retries failures") {
        state.begin_frame(2, [&](AssetId id) { return id != gone; }, {});
        CHECK(state.cache().size() == 2);
        CHECK(state.cache().touch(key_of(kept)).state == ThumbnailState::Ready);
        CHECK(state.cache().touch(key_of(broken)).state == ThumbnailState::Pending);
        CHECK_FALSE(state.pane().key.has_value());
    }

    SECTION("a failed pane of a surviving asset is retried") {
        state.begin_frame(2, keep_all, {});
        CHECK(state.pane().key == key_of(gone));
        CHECK(state.pane().state == ThumbnailState::Pending);
        CHECK(state.cache().touch(key_of(gone)).state == ThumbnailState::Ready);
    }
}

TEST_CASE("an edited material goes back to pending, pane included, and nothing else does",
          "[editor][preview][invalidation]") {
    PreviewState state;
    const AssetId edited = AssetId::generate();
    const AssetId other = AssetId::generate();

    state.begin_frame(1, keep_all, {});
    state.cache().touch(key_of(edited));
    state.cache().touch(key_of(other));
    state.select_pane(key_of(edited));
    state.complete(NextPreview{.key = key_of(edited), .is_pane = false, .slot = 0});
    state.complete(NextPreview{.key = key_of(other), .is_pane = false, .slot = 0});
    state.complete(NextPreview{.key = key_of(edited), .is_pane = true, .slot = 0});

    const std::vector<AssetId> updated = {edited};
    state.begin_frame(1, keep_all, updated);
    CHECK(state.cache().touch(key_of(edited)).state == ThumbnailState::Pending);
    CHECK(state.cache().touch(key_of(other)).state == ThumbnailState::Ready);
    CHECK(state.pane().state == ThumbnailState::Pending);
    // The stale pane is rendered again before the stale thumbnail.
    CHECK(state.next_preview()->is_pane);
}

TEST_CASE("clearing drops every preview and the pane but keeps the retired sets to release",
          "[editor][preview][lifetime]") {
    PreviewState state;
    state.begin_frame(1, keep_all, {});
    state.cache().touch(key_of(AssetId::generate()));
    state.select_pane(key_of(AssetId::generate()));
    state.retire(9);

    state.clear();
    CHECK(state.cache().size() == 0);
    CHECK_FALSE(state.pane().key.has_value());
    CHECK(state.retired_count() == 1);
    state.finish_frame(true);
    state.finish_frame(true);
    CHECK(state.take_releasable(false).size() == 1);
}
