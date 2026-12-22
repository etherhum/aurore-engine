// The editor UI's image tokens (ADR-0047 Decision 3, 0047:T012): opaque, never 0, and checked by
// generation so a removed token resolves to nothing even once its slot is reused.

#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <set>

#include "../editor/ui/image_registry.hpp"

using aurore::editor::ui::ImageRegistry;
using aurore::editor::ui::ImageToken;
using aurore::editor::ui::kNoImage;
namespace rhi = aurore::rhi;

namespace {

rhi::SampledTextureView view_of(std::uint64_t image, std::uint32_t mips = 1) {
    return {.image = rhi::ImageHandle{.id = image}, .mip_count = mips};
}

} // namespace

TEST_CASE("UI image tokens resolve while live and never after removal", "[editor][ui]") {
    ImageRegistry registry;
    CHECK_FALSE(registry.find(kNoImage));

    const ImageToken first = registry.add(view_of(10));
    const ImageToken second = registry.add(view_of(20, 3));
    CHECK(first != kNoImage);
    CHECK(second != kNoImage);
    CHECK(first != second);
    CHECK(registry.size() == 2);
    REQUIRE(registry.find(first));
    CHECK(registry.find(first)->image.id == 10);
    CHECK(registry.find(second)->mip_count == 3);

    // An update keeps the token (a rebuilt font atlas).
    CHECK(registry.update(first, view_of(11)));
    CHECK(registry.find(first)->image.id == 11);

    CHECK(registry.remove(first));
    CHECK_FALSE(registry.find(first));
    CHECK_FALSE(registry.remove(first));
    CHECK_FALSE(registry.update(first, view_of(12)));
    CHECK(registry.size() == 1);

    // The slot is reused under a new generation: the old token stays stale.
    const ImageToken reused = registry.add(view_of(30));
    CHECK(reused != first);
    CHECK(static_cast<std::uint32_t>(reused) == static_cast<std::uint32_t>(first));
    CHECK_FALSE(registry.find(first));
    CHECK(registry.find(reused)->image.id == 30);
    CHECK(registry.find(second)->image.id == 20);
}

TEST_CASE("UI image tokens refuse values the registry never gave", "[editor][ui]") {
    ImageRegistry registry;
    const ImageToken token = registry.add(view_of(1));
    // Another slot, another generation, a slot beyond the table, the slot part zero.
    CHECK_FALSE(registry.find(token + 1));
    CHECK_FALSE(registry.find(token + (ImageToken{1} << 32)));
    CHECK_FALSE(registry.find(ImageToken{1} << 32));
    CHECK_FALSE(registry.find(~ImageToken{0}));
    CHECK_FALSE(registry.remove(token + 1));
    CHECK(registry.size() == 1);
}

TEST_CASE("UI image tokens stay distinct over many reuses of a slot", "[editor][ui]") {
    ImageRegistry registry;
    std::set<ImageToken> seen;
    for (int i = 0; i < 1000; ++i) {
        const ImageToken token = registry.add(view_of(static_cast<std::uint64_t>(i) + 1));
        CHECK(seen.insert(token).second);
        CHECK(registry.remove(token));
    }
    CHECK(registry.size() == 0);
}
