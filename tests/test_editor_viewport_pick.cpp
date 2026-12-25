#include <aurore/ecs/registry.hpp>

#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <cstdint>
#include <limits>
#include <optional>

#include "../editor/selection_state.hpp"
#include "../editor/viewport_pick.hpp"

using aurore::ecs::Entity;
using aurore::ecs::kNullEntity;
using aurore::ecs::Registry;
using aurore::editor::admit_viewport_pick;
using aurore::editor::apply_viewport_pick;
using aurore::editor::RenderSize;
using aurore::editor::same_viewport_image;
using aurore::editor::SelectionState;
using aurore::editor::viewport_density;
using aurore::editor::viewport_image_available;
using aurore::editor::viewport_layout;
using aurore::editor::viewport_texel_at;
using aurore::editor::ViewportImageRegion;
using aurore::editor::ViewportPickInput;
using aurore::editor::ViewportPoint;

namespace {
// A translated 200x100 item that displays its 200x100 rendered extent 1:1.
ViewportImageRegion image_at_offset() {
    return {.min = {.x = 310.5F, .y = 72.25F},
            .max = {.x = 510.5F, .y = 172.25F},
            .width = 200,
            .height = 100,
            .visible = true};
}

ViewportPickInput fresh_click(ViewportPoint position) {
    return {.left_pressed = true, .press_position = position, .image_item_hovered = true};
}
} // namespace

TEST_CASE("Viewport display follows the panel while an explicit render size stays fixed",
          "[editor][viewport_pick]") {
    const auto automatic = viewport_layout({800.75F, 600.5F});
    REQUIRE(automatic);
    CHECK(automatic->render == RenderSize{800, 600});
    CHECK(automatic->display.x == 800);
    CHECK(automatic->display.y == 600);
    CHECK(automatic->offset.x == 0);
    CHECK(automatic->offset.y == 0);

    constexpr RenderSize fixed{1920, 1080};
    const auto small = viewport_layout({800, 600}, fixed);
    REQUIRE(small);
    CHECK(small->render == fixed);
    CHECK(small->display.x == 800);
    CHECK(small->display.y == 450);
    CHECK(small->offset.x == 0);
    CHECK(small->offset.y == 75);
    const ViewportImageRegion image{
        .min = small->offset,
        .max = {small->offset.x + small->display.x, small->offset.y + small->display.y},
        .width = fixed.width,
        .height = fixed.height,
        .visible = true};
    CHECK_FALSE(viewport_texel_at(image, {400, 74}));
    CHECK_FALSE(viewport_texel_at(image, {400, 525}));
    const auto center = viewport_texel_at(image, {400, 300});
    REQUIRE(center);
    CHECK(center->x == 960);
    CHECK(center->y == 540);

    const auto large = viewport_layout({3000, 1440}, fixed);
    REQUIRE(large);
    CHECK(large->render == fixed);
    CHECK(large->display.x == 2560);
    CHECK(large->display.y == 1440);
    CHECK(large->offset.x == 220);
    CHECK(large->offset.y == 0);
}

TEST_CASE("The viewport renders every pixel of the display, or half of them",
          "[editor][viewport_pick]") {
    CHECK(viewport_density(1.0F, false) == 1.0F);
    CHECK(viewport_density(2.0F, false) == 2.0F);
    CHECK(viewport_density(2.0F, true) == 1.0F);
    CHECK(viewport_density(1.0F, true) == 0.5F);
    for (const float none : {0.0F, -2.0F, std::numeric_limits<float>::quiet_NaN(),
                             std::numeric_limits<float>::infinity()}) {
        CHECK(viewport_density(none, false) == 1.0F);
    }

    // At 200% a half unit is a pixel, which the image keeps.
    const auto retina = viewport_layout({800.75F, 600.5F}, std::nullopt, 2.0F);
    REQUIRE(retina);
    CHECK(retina->render == RenderSize{1601, 1201});
    CHECK(retina->display.x == 800.5F);
    CHECK(retina->display.y == 600.5F);
    CHECK(retina->offset.x == 0);
    CHECK(retina->offset.y == 0);

    const auto half = viewport_layout({801, 600}, std::nullopt, 0.5F);
    REQUIRE(half);
    CHECK(half->render == RenderSize{400, 300});
    CHECK(half->display.x == 800);
    CHECK(half->display.y == 600);

    // A fixed extent does not know the display.
    constexpr RenderSize fixed{1920, 1080};
    for (const float density : {0.5F, 1.0F, 2.0F}) {
        const auto layout = viewport_layout({800, 600}, fixed, density);
        REQUIRE(layout);
        CHECK(layout->render == fixed);
        CHECK(layout->display.x == 800);
        CHECK(layout->display.y == 450);
        CHECK(layout->offset.y == 75);
    }
}

TEST_CASE("A click selects the pixel under the pointer at any density", "[editor][viewport_pick]") {
    for (const float density : {0.5F, 1.0F, 2.0F}) {
        CAPTURE(density);
        const auto layout = viewport_layout({300, 200}, std::nullopt, density);
        REQUIRE(layout);
        const ViewportPoint min{.x = 40, .y = 60};
        const ViewportImageRegion image{
            .min = min,
            .max = {.x = min.x + layout->display.x, .y = min.y + layout->display.y},
            .width = static_cast<std::uint32_t>(layout->render.width),
            .height = static_cast<std::uint32_t>(layout->render.height),
            .visible = true};
        // The two sides of an edge drawn between the texels 99 and 100.
        const float edge = min.x + 100.0F / density;
        const auto before = viewport_texel_at(image, {.x = edge - 0.25F / density, .y = 100});
        const auto after = viewport_texel_at(image, {.x = edge + 0.25F / density, .y = 100});
        REQUIRE(before);
        REQUIRE(after);
        CHECK(before->x == 99);
        CHECK(after->x == 100);
        CHECK(after->y == static_cast<std::uint32_t>(40.0F * density));
    }
}

TEST_CASE("Invalid panel or render dimensions do not request viewport targets",
          "[editor][viewport_pick]") {
    CHECK_FALSE(viewport_layout({0.5F, 100}));
    CHECK_FALSE(viewport_layout({100, 0}, RenderSize{320, 240}));
    CHECK_FALSE(viewport_layout({100, std::numeric_limits<float>::quiet_NaN()}));
    CHECK_FALSE(viewport_layout({std::numeric_limits<float>::max(), 100}));
    CHECK_FALSE(viewport_layout({1.5F, 100}, std::nullopt, 0.5F)); // less than a pixel
    CHECK_FALSE(viewport_layout({2.0e9F, 100}, std::nullopt, 2.0F));
    CHECK_FALSE(viewport_layout({100, 100}, std::nullopt, std::numeric_limits<float>::quiet_NaN()));
    CHECK_FALSE(viewport_layout({100, 100}, RenderSize{-1, 200}));
    CHECK_FALSE(viewport_layout({100, 100}, RenderSize{320, 0}));
    CHECK_FALSE(
        viewport_layout({100, 100}, RenderSize{aurore::editor::kMaxRenderDimension + 1, 1}));
}

TEST_CASE("Viewport texel mapping admits the half-open image rectangle",
          "[editor][viewport_pick]") {
    const ViewportImageRegion image = image_at_offset();

    SECTION("top-left corner is texel zero") {
        const auto texel = viewport_texel_at(image, image.min);
        REQUIRE(texel);
        CHECK(texel->x == 0);
        CHECK(texel->y == 0);
    }
    SECTION("the last representable point inside the maximum edge is the last texel") {
        const auto texel = viewport_texel_at(image, {.x = std::nextafter(image.max.x, 0.0F),
                                                     .y = std::nextafter(image.max.y, 0.0F)});
        REQUIRE(texel);
        CHECK(texel->x == 199);
        CHECK(texel->y == 99);
    }
    SECTION("maximum edges and anything beyond are outside, never clamped") {
        CHECK_FALSE(viewport_texel_at(image, {.x = image.max.x, .y = 100.0F + image.min.y}));
        CHECK_FALSE(viewport_texel_at(image, {.x = 400.0F, .y = image.max.y}));
        CHECK_FALSE(viewport_texel_at(image, image.max));
        CHECK_FALSE(viewport_texel_at(image, {.x = 9000.0F, .y = 90.0F}));
    }
    SECTION("points before the minimum edges are outside") {
        CHECK_FALSE(
            viewport_texel_at(image, {.x = std::nextafter(image.min.x, 0.0F), .y = 100.0F}));
        CHECK_FALSE(
            viewport_texel_at(image, {.x = 400.0F, .y = std::nextafter(image.min.y, 0.0F)}));
        CHECK_FALSE(viewport_texel_at(image, {.x = 0.0F, .y = 0.0F}));
    }
}

TEST_CASE("Viewport texel mapping floors without a flip and scales displayed size to extent",
          "[editor][viewport_pick]") {
    SECTION("fractional pointer positions floor rather than round") {
        const ViewportImageRegion image = image_at_offset();
        const auto just_before =
            viewport_texel_at(image, {.x = image.min.x + 0.99F, .y = image.min.y + 0.99F});
        const auto exactly_one =
            viewport_texel_at(image, {.x = image.min.x + 1.0F, .y = image.min.y + 1.0F});
        REQUIRE(just_before);
        REQUIRE(exactly_one);
        CHECK(just_before->x == 0);
        CHECK(just_before->y == 0);
        CHECK(exactly_one->x == 1);
        CHECK(exactly_one->y == 1);
    }
    SECTION("rows grow downward: the top of the item is texel row zero") {
        const ViewportImageRegion image = image_at_offset();
        const auto top =
            viewport_texel_at(image, {.x = image.min.x + 5.0F, .y = image.min.y + 2.0F});
        const auto bottom =
            viewport_texel_at(image, {.x = image.min.x + 5.0F, .y = image.min.y + 97.5F});
        REQUIRE(top);
        REQUIRE(bottom);
        CHECK(top->y == 2);
        CHECK(bottom->y == 97);
    }
    SECTION("a smaller displayed item maps proportionally onto a larger rendered extent") {
        const ViewportImageRegion image{.min = {.x = 20.0F, .y = 40.0F},
                                        .max = {.x = 120.0F, .y = 90.0F},
                                        .width = 200,
                                        .height = 100,
                                        .visible = true};
        const auto texel = viewport_texel_at(image, {.x = 69.95F, .y = 64.9F});
        REQUIRE(texel);
        CHECK(texel->x == 99); // floor(49.95 / 100 * 200)
        CHECK(texel->y == 49); // floor(24.9 / 50 * 100)
        const auto far_corner = viewport_texel_at(image, {.x = 119.99F, .y = 89.99F});
        REQUIRE(far_corner);
        CHECK(far_corner->x == 199);
        CHECK(far_corner->y == 99);
    }
    SECTION("a larger displayed item maps down onto a smaller rendered extent") {
        const ViewportImageRegion image{.min = {.x = 0.0F, .y = 0.0F},
                                        .max = {.x = 300.0F, .y = 150.0F},
                                        .width = 200,
                                        .height = 100,
                                        .visible = true};
        const auto texel = viewport_texel_at(image, {.x = 299.0F, .y = 149.0F});
        REQUIRE(texel);
        CHECK(texel->x == 199);
        CHECK(texel->y == 99);
        const auto fractional = viewport_texel_at(image, {.x = 1.4F, .y = 1.4F});
        REQUIRE(fractional);
        CHECK(fractional->x == 0);
        CHECK(fractional->y == 0);
        const auto next = viewport_texel_at(image, {.x = 1.6F, .y = 1.6F});
        REQUIRE(next);
        CHECK(next->x == 1);
        CHECK(next->y == 1);
    }
}

TEST_CASE("Unavailable or malformed images and pointers are never mapped",
          "[editor][viewport_pick]") {
    const float nan = std::numeric_limits<float>::quiet_NaN();
    const float inf = std::numeric_limits<float>::infinity();
    const ViewportPoint inside{.x = 400.0F, .y = 100.0F};
    ViewportImageRegion image = image_at_offset();
    REQUIRE(viewport_texel_at(image, inside));

    SECTION("hidden, collapsed or clipped item") {
        image.visible = false;
        CHECK_FALSE(viewport_image_available(image));
        CHECK_FALSE(viewport_texel_at(image, inside));
    }
    SECTION("zero rendered extent") {
        image.width = 0;
        CHECK_FALSE(viewport_texel_at(image, inside));
        image = image_at_offset();
        image.height = 0;
        CHECK_FALSE(viewport_texel_at(image, inside));
    }
    SECTION("zero-area and inverted displayed size") {
        image.max.x = image.min.x;
        CHECK_FALSE(viewport_texel_at(image, inside));
        image = image_at_offset();
        image.max.y = image.min.y - 1.0F;
        CHECK_FALSE(viewport_texel_at(image, inside));
    }
    SECTION("nonfinite image values") {
        image.min.x = nan;
        CHECK_FALSE(viewport_texel_at(image, inside));
        image = image_at_offset();
        image.max.y = inf;
        CHECK_FALSE(viewport_texel_at(image, inside));
    }
    SECTION("nonfinite pointer") {
        CHECK_FALSE(viewport_texel_at(image, {.x = nan, .y = 100.0F}));
        CHECK_FALSE(viewport_texel_at(image, {.x = 400.0F, .y = inf}));
    }
}

TEST_CASE("Image identity detects a moved, resized or re-extended item",
          "[editor][viewport_pick]") {
    const ViewportImageRegion image = image_at_offset();
    CHECK(same_viewport_image(image, image_at_offset()));

    ViewportImageRegion changed = image;
    changed.min.x += 1.0F;
    CHECK_FALSE(same_viewport_image(image, changed));
    changed = image;
    changed.max.y += 1.0F;
    CHECK_FALSE(same_viewport_image(image, changed));
    changed = image;
    changed.width = 201;
    CHECK_FALSE(same_viewport_image(image, changed));
    changed = image;
    changed.visible = false;
    CHECK_FALSE(same_viewport_image(image, changed));
}

TEST_CASE("Only a fresh, unowned image-local left press is admitted as a pick",
          "[editor][viewport_pick]") {
    const ViewportImageRegion image = image_at_offset();
    const ViewportPoint inside{.x = 360.0F, .y = 120.0F};
    {
        const auto texel = admit_viewport_pick(image, fresh_click(inside));
        REQUIRE(texel);
        CHECK(texel->x == 49);
        CHECK(texel->y == 47);
    }

    ViewportPickInput input = fresh_click(inside);
    SECTION("a held or repeated left button is not a fresh press") {
        input.left_pressed = false;
        CHECK_FALSE(admit_viewport_pick(image, input));
    }
    SECTION("blocked by popups, active widgets or an overlapping window") {
        input.image_item_hovered = false;
        CHECK_FALSE(admit_viewport_pick(image, input));
    }
    SECTION("active drag and drop") {
        input.drag_drop_active = true;
        CHECK_FALSE(admit_viewport_pick(image, input));
    }
    SECTION("orbit, pan and wheel gestures own the pointer") {
        input.right_down = true;
        CHECK_FALSE(admit_viewport_pick(image, input));
        input = fresh_click(inside);
        input.middle_down = true;
        CHECK_FALSE(admit_viewport_pick(image, input));
        input = fresh_click(inside);
        input.wheel_active = true;
        CHECK_FALSE(admit_viewport_pick(image, input));
    }
    SECTION("gizmo hover or manipulation") {
        input.gizmo_owns_pointer = true;
        CHECK_FALSE(admit_viewport_pick(image, input));
    }
    SECTION("a press that originated outside the image is not a pick even if hover now matches") {
        input.press_position = {.x = image.max.x, .y = 120.0F};
        CHECK_FALSE(admit_viewport_pick(image, input));
        input.press_position = {.x = 5.0F, .y = 5.0F};
        CHECK_FALSE(admit_viewport_pick(image, input));
    }
    SECTION("an unavailable image is not a pick") {
        ViewportImageRegion hidden = image;
        hidden.visible = false;
        CHECK_FALSE(admit_viewport_pick(hidden, input));
    }
}

TEST_CASE("An admitted pick selects live zero, genuine background clears, unavailable preserves",
          "[editor][viewport_pick][selection]") {
    Registry registry;
    const Entity first = registry.create();
    const Entity second = registry.create();
    REQUIRE((first == Entity{0, 0}));
    SelectionState selection;
    const aurore::editor::ViewportTexel texel{.x = 7, .y = 9};

    SECTION("a live {0,0} handle is a hit") {
        CHECK(apply_viewport_pick(selection, registry, texel,
                                  [&](std::uint32_t, std::uint32_t, std::uint64_t) {
                                      return std::optional<Entity>{first};
                                  }));
        CHECK(selection.selected(registry) == first);
    }
    SECTION("the reader receives the requested texel and the current scene epoch") {
        selection.scene_replaced();
        const std::uint64_t epoch = selection.scene_epoch();
        std::uint32_t seen_x = 0;
        std::uint32_t seen_y = 0;
        std::uint64_t seen_epoch = 0;
        CHECK(apply_viewport_pick(selection, registry, texel,
                                  [&](std::uint32_t x, std::uint32_t y, std::uint64_t scene_epoch) {
                                      seen_x = x;
                                      seen_y = y;
                                      seen_epoch = scene_epoch;
                                      return std::optional<Entity>{second};
                                  }));
        CHECK(seen_x == 7);
        CHECK(seen_y == 9);
        CHECK(seen_epoch == epoch);
        CHECK(selection.selected(registry) == second);
    }
    SECTION("background clears the shared selection") {
        selection.select(registry, first);
        CHECK(apply_viewport_pick(selection, registry, texel,
                                  [](std::uint32_t, std::uint32_t, std::uint64_t) {
                                      return std::optional<Entity>{kNullEntity};
                                  }));
        CHECK(selection.selected(registry) == kNullEntity);
    }
    SECTION("an unavailable frame is not background and keeps the selection") {
        selection.select(registry, first);
        CHECK_FALSE(apply_viewport_pick(
            selection, registry, texel,
            [](std::uint32_t, std::uint32_t, std::uint64_t) { return std::optional<Entity>{}; }));
        CHECK(selection.selected(registry) == first);
    }
    SECTION("a picked handle whose slot was recycled never selects the replacement") {
        selection.select(registry, first);
        registry.destroy(second);
        const Entity recycled = registry.create();
        REQUIRE(recycled.index == second.index);
        CHECK_FALSE(apply_viewport_pick(selection, registry, texel,
                                        [&](std::uint32_t, std::uint32_t, std::uint64_t) {
                                            return std::optional<Entity>{second};
                                        }));
        CHECK(selection.selected(registry) == first);
    }
    SECTION("a result that arrives after a newer explicit selection loses") {
        selection.select(registry, first);
        CHECK_FALSE(apply_viewport_pick(selection, registry, texel,
                                        [&](std::uint32_t, std::uint32_t, std::uint64_t) {
                                            selection.select(registry, second);
                                            return std::optional<Entity>{kNullEntity};
                                        }));
        CHECK(selection.selected(registry) == second);
    }
    SECTION("with the key held it adds, takes out, and misses without effect") {
        const auto pick = [&](std::optional<Entity> hit) {
            return apply_viewport_pick(
                selection, registry, texel,
                [&](std::uint32_t, std::uint32_t, std::uint64_t) { return hit; }, true);
        };
        CHECK(pick(first));
        CHECK(pick(second));
        CHECK(selection.all(registry).size() == 2);
        CHECK(selection.selected(registry) == second);
        CHECK(pick(kNullEntity)); // the background
        CHECK_FALSE(pick(std::nullopt));
        CHECK(selection.all(registry).size() == 2);
        CHECK(pick(second));
        CHECK(selection.all(registry).size() == 1);
        CHECK(selection.selected(registry) == first);
    }
}
