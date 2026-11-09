#include <aurore/assets/asset_id.hpp>

#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <set>
#include <unordered_set>

#include "../editor/thumbnail_cache.hpp"

using aurore::assets::AssetId;
using aurore::assets::AssetKind;
using aurore::editor::PreviewKey;
using aurore::editor::PreviewKeyHash;
using aurore::editor::ThumbnailCache;
using aurore::editor::ThumbnailState;

namespace {

AssetId id_of(std::uint8_t n) {
    AssetId id;
    id.bytes[0] = n;
    id.bytes[15] = static_cast<std::uint8_t>(n * 7 + 1);
    return id;
}

PreviewKey key_of(std::uint8_t n, AssetKind kind = AssetKind::Mesh) {
    return PreviewKey{.id = id_of(n), .kind = kind};
}

} // namespace

TEST_CASE("PreviewKeyHash distinguishes kind and id", "[editor][preview]") {
    std::unordered_set<PreviewKey, PreviewKeyHash> keys;
    keys.insert(key_of(1, AssetKind::Mesh));
    keys.insert(key_of(1, AssetKind::Texture));
    keys.insert(key_of(2, AssetKind::Mesh));
    keys.insert(key_of(1, AssetKind::Mesh));
    CHECK(keys.size() == 3);
    CHECK(PreviewKeyHash{}(key_of(1, AssetKind::Mesh)) !=
          PreviewKeyHash{}(key_of(1, AssetKind::Texture)));
}

TEST_CASE("a key goes Pending to Ready through its request", "[editor][preview]") {
    ThumbnailCache cache;
    cache.begin_frame();
    const auto lookup = cache.touch(key_of(1));
    CHECK(lookup.state == ThumbnailState::Pending);
    REQUIRE(lookup.slot.has_value());

    const auto request = cache.next_request();
    REQUIRE(request.has_value());
    CHECK(request->key == key_of(1));
    CHECK(request->slot == *lookup.slot);
    CHECK(cache.next_request().has_value()); // not consumed

    cache.complete(key_of(1));
    CHECK_FALSE(cache.next_request().has_value());
    const auto ready = cache.touch(key_of(1));
    CHECK(ready.state == ThumbnailState::Ready);
    CHECK(ready.slot == lookup.slot);
}

TEST_CASE("complete and fail ignore unknown and non-pending keys", "[editor][preview]") {
    ThumbnailCache cache;
    cache.begin_frame();
    cache.complete(key_of(9));
    cache.fail(key_of(9));
    CHECK(cache.size() == 0);

    (void)cache.touch(key_of(1));
    cache.complete(key_of(1));
    cache.fail(key_of(1));
    CHECK(cache.touch(key_of(1)).state == ThumbnailState::Ready);
}

TEST_CASE("requests are served first in, first out", "[editor][preview]") {
    ThumbnailCache cache;
    cache.begin_frame();
    (void)cache.touch(key_of(1));
    (void)cache.touch(key_of(2));
    (void)cache.touch(key_of(3));

    REQUIRE(cache.next_request());
    CHECK(cache.next_request()->key == key_of(1));
    cache.complete(key_of(1));
    CHECK(cache.next_request()->key == key_of(2));
    cache.complete(key_of(2));
    CHECK(cache.next_request()->key == key_of(3));
    cache.complete(key_of(3));
    CHECK_FALSE(cache.next_request().has_value());
}

TEST_CASE("pending entries not visible are skipped and keep their place", "[editor][preview]") {
    ThumbnailCache cache;
    cache.begin_frame();
    (void)cache.touch(key_of(1));
    (void)cache.touch(key_of(2));

    cache.begin_frame();
    (void)cache.touch(key_of(2));
    REQUIRE(cache.next_request());
    CHECK(cache.next_request()->key == key_of(2));

    cache.begin_frame();
    CHECK_FALSE(cache.next_request().has_value()); // nothing visible

    (void)cache.touch(key_of(2));
    (void)cache.touch(key_of(1));
    CHECK(cache.next_request()->key == key_of(1)); // 1 queued before 2
}

TEST_CASE("the least recently used invisible entry is evicted", "[editor][preview]") {
    ThumbnailCache cache(2);
    cache.begin_frame();
    const auto a = cache.touch(key_of(1));
    const auto b = cache.touch(key_of(2));
    cache.complete(key_of(1));
    cache.complete(key_of(2));

    cache.begin_frame();
    (void)cache.touch(key_of(1)); // 2 is now the least recent
    const auto c = cache.touch(key_of(3));
    CHECK(c.state == ThumbnailState::Pending);
    CHECK(c.slot == b.slot); // took 2's slot, is not shown as Ready
    CHECK(cache.size() == 2);

    cache.begin_frame();
    const auto a_again = cache.touch(key_of(1));
    CHECK(a_again.state == ThumbnailState::Ready);
    CHECK(a_again.slot == a.slot);

    // 2 was evicted: it comes back Pending (and evicts 3, the least recent invisible one).
    const auto b_again = cache.touch(key_of(2));
    CHECK(b_again.state == ThumbnailState::Pending);
    CHECK(b_again.slot == c.slot);
    CHECK(cache.size() == 2);
}

TEST_CASE("visible entries are never evicted", "[editor][preview]") {
    ThumbnailCache cache(2);
    cache.begin_frame();
    const auto a = cache.touch(key_of(1));
    const auto b = cache.touch(key_of(2));
    cache.complete(key_of(1));
    cache.complete(key_of(2));

    const auto c = cache.touch(key_of(3));
    CHECK(c.state == ThumbnailState::Pending);
    CHECK_FALSE(c.slot.has_value());
    CHECK(cache.size() == 2);
    CHECK(cache.touch(key_of(1)).slot == a.slot);
    CHECK(cache.touch(key_of(2)).slot == b.slot);
    CHECK(cache.touch(key_of(1)).state == ThumbnailState::Ready);
    CHECK_FALSE(cache.next_request().has_value());
}

TEST_CASE("slots stay below capacity and are distinct per live entry", "[editor][preview]") {
    constexpr std::size_t kCapacity = 4;
    ThumbnailCache cache(kCapacity);
    for (std::uint8_t frame = 0; frame < 20; ++frame) {
        cache.begin_frame();
        std::set<std::uint32_t> slots;
        for (std::uint8_t k = 0; k < 3; ++k) {
            const auto lookup = cache.touch(key_of(static_cast<std::uint8_t>(frame + k)));
            REQUIRE(lookup.slot.has_value());
            CHECK(*lookup.slot < kCapacity);
            slots.insert(*lookup.slot);
        }
        CHECK(slots.size() == 3);
        CHECK(cache.size() <= kCapacity);
    }
}

TEST_CASE("invalidate re-pends every kind of one id and keeps slots", "[editor][preview]") {
    ThumbnailCache cache;
    cache.begin_frame();
    const auto mesh = cache.touch(key_of(1, AssetKind::Mesh));
    const auto tex = cache.touch(key_of(1, AssetKind::Texture));
    const auto other = cache.touch(key_of(2));
    cache.complete(key_of(1, AssetKind::Mesh));
    cache.complete(key_of(1, AssetKind::Texture));
    cache.complete(key_of(2));
    CHECK_FALSE(cache.next_request().has_value());

    cache.invalidate(id_of(1));
    const auto mesh_after = cache.touch(key_of(1, AssetKind::Mesh));
    const auto tex_after = cache.touch(key_of(1, AssetKind::Texture));
    CHECK(mesh_after.state == ThumbnailState::Pending);
    CHECK(tex_after.state == ThumbnailState::Pending);
    CHECK(mesh_after.slot == mesh.slot);
    CHECK(tex_after.slot == tex.slot);
    CHECK(cache.touch(key_of(2)).state == ThumbnailState::Ready);
    CHECK(cache.touch(key_of(2)).slot == other.slot);

    REQUIRE(cache.next_request());
    CHECK(cache.next_request()->key == key_of(1, AssetKind::Mesh));
    cache.complete(key_of(1, AssetKind::Mesh));
    CHECK(cache.next_request()->key == key_of(1, AssetKind::Texture));
}

TEST_CASE("invalidate_all re-queues at the back of the pending ones", "[editor][preview]") {
    ThumbnailCache cache;
    cache.begin_frame();
    (void)cache.touch(key_of(1));
    (void)cache.touch(key_of(2));
    cache.complete(key_of(2));

    cache.invalidate_all();
    CHECK(cache.touch(key_of(2)).state == ThumbnailState::Pending);
    CHECK(cache.next_request()->key == key_of(1)); // already pending: kept its place
    cache.complete(key_of(1));
    CHECK(cache.next_request()->key == key_of(2));
}

TEST_CASE("failed entries are not requested until invalidated", "[editor][preview]") {
    ThumbnailCache cache;
    cache.begin_frame();
    const auto lookup = cache.touch(key_of(1));
    cache.fail(key_of(1));
    CHECK_FALSE(cache.next_request().has_value());
    const auto failed = cache.touch(key_of(1));
    CHECK(failed.state == ThumbnailState::Failed);
    CHECK(failed.slot == lookup.slot);

    cache.invalidate(id_of(1));
    CHECK(cache.touch(key_of(1)).state == ThumbnailState::Pending);
    REQUIRE(cache.next_request());
    CHECK(cache.next_request()->key == key_of(1));

    cache.fail(key_of(1));
    cache.invalidate_all();
    REQUIRE(cache.next_request());
}

TEST_CASE("retry_failed re-pends only the failed entries", "[editor][preview]") {
    ThumbnailCache cache;
    cache.begin_frame();
    static_cast<void>(cache.touch(key_of(1)));
    static_cast<void>(cache.touch(key_of(2)));
    static_cast<void>(cache.touch(key_of(3)));
    cache.complete(key_of(1));
    cache.fail(key_of(2));
    CHECK(cache.next_request()->key == key_of(3));

    cache.retry_failed();

    CHECK(cache.touch(key_of(1)).state == ThumbnailState::Ready);
    CHECK(cache.touch(key_of(2)).state == ThumbnailState::Pending);
    // The retried entry queues behind the one that was already pending.
    CHECK(cache.next_request()->key == key_of(3));
    cache.complete(key_of(3));
    CHECK(cache.next_request()->key == key_of(2));
}

TEST_CASE("retain drops vanished ids and frees their slots", "[editor][preview]") {
    ThumbnailCache cache(2);
    cache.begin_frame();
    const auto a = cache.touch(key_of(1));
    (void)cache.touch(key_of(2));

    cache.retain([](AssetId id) { return id == id_of(2); });
    CHECK(cache.size() == 1);
    REQUIRE(cache.next_request());
    CHECK(cache.next_request()->key == key_of(2));

    const auto c = cache.touch(key_of(3));
    CHECK(c.slot == a.slot);
    CHECK(cache.size() == 2);
    CHECK(cache.touch(key_of(1)).slot == std::nullopt); // dropped, and no free slot
}

TEST_CASE("clear drops everything", "[editor][preview]") {
    ThumbnailCache cache(2);
    cache.begin_frame();
    (void)cache.touch(key_of(1));
    (void)cache.touch(key_of(2));
    cache.complete(key_of(1));

    cache.clear();
    CHECK(cache.size() == 0);
    CHECK_FALSE(cache.next_request().has_value());
    const auto lookup = cache.touch(key_of(1));
    CHECK(lookup.state == ThumbnailState::Pending);
    CHECK(lookup.slot == 0u);
}

TEST_CASE("capacity 0 behaves as 1", "[editor][preview]") {
    ThumbnailCache cache(0);
    CHECK(cache.capacity() == 1);
    cache.begin_frame();
    CHECK(cache.touch(key_of(1)).slot == 0u);
    CHECK_FALSE(cache.touch(key_of(2)).slot.has_value());
    cache.begin_frame();
    CHECK(cache.touch(key_of(2)).slot == 0u);
    CHECK(cache.size() == 1);
}

TEST_CASE("the default capacity holds 256 entries over time", "[editor][preview]") {
    ThumbnailCache big;
    for (int i = 0; i < 300; ++i) {
        big.begin_frame();
        AssetId id;
        id.bytes[0] = static_cast<std::uint8_t>(i & 0xFF);
        id.bytes[1] = static_cast<std::uint8_t>(i >> 8);
        REQUIRE(big.touch(PreviewKey{.id = id}).slot.has_value());
    }
    CHECK(big.capacity() == 256);
    CHECK(big.size() == 256);
}
