#include <aurore/assets/mesh_data.hpp>
#include <aurore/lighting/cluster_config.hpp>
#include <aurore/scene_renderer/scene_logic.hpp>
#include <aurore/shadows/cascade_math.hpp>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <glm/gtc/matrix_transform.hpp>
#include <limits>
#include <span>
#include <vector>

using namespace aurore;
using namespace aurore::scene_renderer;
using Catch::Approx;

namespace {

lighting::LightData directional(float intensity, float dir_x = 0.0F) {
    lighting::LightData light;
    light.type = static_cast<std::uint32_t>(lighting::LightType::Directional);
    light.position_or_direction[0] = dir_x;
    light.position_or_direction[1] = -1.0F;
    light.position_or_direction[2] = 0.0F;
    light.intensity = intensity;
    return light;
}

lighting::LightData point(float x) {
    lighting::LightData light;
    light.type = static_cast<std::uint32_t>(lighting::LightType::Point);
    light.position_or_direction[0] = x;
    light.range = 2.0F;
    return light;
}

} // namespace

TEST_CASE("make_instance lays out the model column-major with colour, id and flags",
          "[scene_renderer]") {
    Draw draw;
    draw.model = glm::translate(core::Mat4{1.0F}, core::Vec3{1.0F, 2.0F, 3.0F}) *
                 glm::scale(core::Mat4{1.0F}, core::Vec3{2.0F, 3.0F, 4.0F});
    draw.color = {0.1F, 0.2F, 0.3F, 0.4F};
    draw.entity_index = 7;
    draw.entity_generation = 9;
    draw.flags = kInstanceFlagUnlit;

    const InstanceData instance = make_instance(draw);

    // Column-major: the scale sits on the diagonal, the translation in elements 12..14.
    CHECK(instance.model[0] == Approx(2.0F));
    CHECK(instance.model[5] == Approx(3.0F));
    CHECK(instance.model[10] == Approx(4.0F));
    CHECK(instance.model[12] == Approx(1.0F));
    CHECK(instance.model[13] == Approx(2.0F));
    CHECK(instance.model[14] == Approx(3.0F));
    CHECK(instance.model[15] == Approx(1.0F));
    CHECK(instance.color[0] == Approx(0.1F));
    CHECK(instance.color[3] == Approx(0.4F));
    CHECK(instance.entity_index == 7);
    CHECK(instance.entity_generation == 9);
    CHECK(instance.flags == kInstanceFlagUnlit);
    CHECK(instance.reserved == 0);
}

TEST_CASE("winding_variant flips only for an odd number of mirrored axes", "[scene_renderer]") {
    const core::Mat4 identity{1.0F};
    CHECK(winding_variant(identity) == WindingVariant::CounterClockwise);
    CHECK(winding_variant(glm::scale(identity, core::Vec3{2.0F, 0.5F, 3.0F})) ==
          WindingVariant::CounterClockwise);

    // One negative axis mirrors the mesh (a glTF mirrored node): winding reverses.
    CHECK(winding_variant(glm::scale(identity, core::Vec3{-1.0F, 1.0F, 1.0F})) ==
          WindingVariant::Clockwise);
    CHECK(winding_variant(glm::scale(identity, core::Vec3{1.0F, 1.0F, -3.0F})) ==
          WindingVariant::Clockwise);

    // Two negative axes are a rotation by 180 degrees: winding is preserved.
    CHECK(winding_variant(glm::scale(identity, core::Vec3{-1.0F, -1.0F, 1.0F})) ==
          WindingVariant::CounterClockwise);
    // Three negative axes mirror again.
    CHECK(winding_variant(glm::scale(identity, core::Vec3{-1.0F, -1.0F, -1.0F})) ==
          WindingVariant::Clockwise);

    // Translation and rotation never change the variant; the sign is independent of parent order.
    const core::Mat4 rotated = glm::rotate(identity, 1.0F, core::Vec3{0.0F, 1.0F, 0.0F});
    const core::Mat4 mirror = glm::scale(identity, core::Vec3{-1.0F, 1.0F, 1.0F});
    CHECK(winding_variant(glm::translate(rotated, core::Vec3{4.0F, 5.0F, 6.0F})) ==
          WindingVariant::CounterClockwise);
    CHECK(winding_variant(rotated * mirror) == WindingVariant::Clockwise);
    CHECK(winding_variant(mirror * rotated) == WindingVariant::Clockwise);

    // A collapsed (zero-scale) model is not mirrored.
    CHECK(winding_variant(glm::scale(identity, core::Vec3{0.0F, 1.0F, 1.0F})) ==
          WindingVariant::CounterClockwise);
}

TEST_CASE("group_draws_by_winding keeps input order inside each variant", "[scene_renderer]") {
    const core::Mat4 identity{1.0F};
    const core::Mat4 mirror = glm::scale(identity, core::Vec3{-1.0F, 1.0F, 1.0F});
    std::vector<Draw> draws(5);
    draws[0].model = identity;
    draws[1].model = mirror;
    draws[2].model = identity;
    draws[3].model = mirror;
    draws[4].model = identity;

    const DrawOrder grouped = group_draws_by_winding(draws);
    REQUIRE(grouped.order.size() == 5);
    CHECK(grouped.clockwise_begin == 3);
    CHECK(grouped.order == std::vector<std::uint32_t>{0, 2, 4, 1, 3});

    const DrawOrder empty = group_draws_by_winding({});
    CHECK(empty.order.empty());
    CHECK(empty.clockwise_begin == 0);

    std::vector<Draw> only_mirrored(2);
    only_mirrored[0].model = mirror;
    only_mirrored[1].model = mirror;
    const DrawOrder all_clockwise = group_draws_by_winding(only_mirrored);
    CHECK(all_clockwise.clockwise_begin == 0);
    CHECK(all_clockwise.order == std::vector<std::uint32_t>{0, 1});
}

TEST_CASE("prepare_lights puts the first directional light at slot 0", "[scene_renderer]") {
    const std::vector<lighting::LightData> input = {point(1.0F), directional(0.6F, 0.25F),
                                                    point(2.0F)};
    const LightSet set = prepare_lights(input);

    REQUIRE(set.lights.size() == 3);
    CHECK(set.has_sun);
    CHECK(set.lights[0].type == static_cast<std::uint32_t>(lighting::LightType::Directional));
    CHECK(set.lights[0].intensity == Approx(0.6F));
    CHECK(set.lights[0].position_or_direction[0] == Approx(0.25F));
    // Point lights follow in input order.
    CHECK(set.lights[1].position_or_direction[0] == Approx(1.0F));
    CHECK(set.lights[2].position_or_direction[0] == Approx(2.0F));
    CHECK(set.ignored_directional == 0);
    CHECK(set.ignored_punctual == 0);
}

TEST_CASE("prepare_lights supplies a zero-intensity sun when none is given", "[scene_renderer]") {
    SECTION("empty input") {
        const LightSet set = prepare_lights({});
        REQUIRE(set.lights.size() == 1);
        CHECK_FALSE(set.has_sun);
        CHECK(set.lights[0].type == static_cast<std::uint32_t>(lighting::LightType::Directional));
        CHECK(set.lights[0].intensity == 0.0F);
    }
    SECTION("points only") {
        const std::vector<lighting::LightData> input = {point(5.0F), point(6.0F)};
        const LightSet set = prepare_lights(input);
        REQUIRE(set.lights.size() == 3);
        CHECK_FALSE(set.has_sun);
        CHECK(set.lights[0].intensity == 0.0F);
        CHECK(set.lights[0].type == static_cast<std::uint32_t>(lighting::LightType::Directional));
        CHECK(set.lights[1].position_or_direction[0] == Approx(5.0F));
        CHECK(set.lights[2].position_or_direction[0] == Approx(6.0F));
    }
}

TEST_CASE("prepare_lights ignores extra directional lights and point lights past the limit",
          "[scene_renderer]") {
    SECTION("further directional lights are counted, not used") {
        const std::vector<lighting::LightData> input = {directional(1.0F), directional(2.0F),
                                                        point(1.0F), directional(3.0F)};
        const LightSet set = prepare_lights(input);
        REQUIRE(set.lights.size() == 2);
        CHECK(set.lights[0].intensity == Approx(1.0F));
        CHECK(set.ignored_directional == 2);
        CHECK(set.ignored_punctual == 0);
    }
    SECTION("exactly kMaxLights fit, one more is ignored") {
        std::vector<lighting::LightData> input = {directional(1.0F)};
        input.reserve(lighting::kMaxLights + 2);
        for (std::uint32_t i = 0; i < lighting::kMaxLights - 1; ++i) {
            input.push_back(point(static_cast<float>(i)));
        }
        LightSet set = prepare_lights(input);
        CHECK(set.lights.size() == lighting::kMaxLights);
        CHECK(set.ignored_punctual == 0);

        input.push_back(point(999.0F));
        input.push_back(point(1000.0F));
        set = prepare_lights(input);
        CHECK(set.lights.size() == lighting::kMaxLights);
        CHECK(set.ignored_punctual == 2);
        // The first points are kept in order, the overflow is dropped from the end.
        CHECK(set.lights.back().position_or_direction[0] ==
              Approx(static_cast<float>(lighting::kMaxLights - 2)));
    }
    SECTION("spots share the places with the point lights, in input order") {
        lighting::LightData spot = point(1.0F);
        spot.type = static_cast<std::uint32_t>(lighting::LightType::Spot);
        std::vector<lighting::LightData> input = {point(0.0F), spot};
        LightSet set = prepare_lights(input);
        REQUIRE(set.lights.size() == 3);
        CHECK(set.lights[2].type == spot.type);
        input.resize(lighting::kMaxLights + 1, spot);
        set = prepare_lights(input);
        CHECK(set.lights.size() == lighting::kMaxLights);
        CHECK(set.ignored_punctual == 2);
    }
    SECTION("a missing sun leaves room for 63 point lights") {
        std::vector<lighting::LightData> input;
        input.reserve(lighting::kMaxLights);
        for (std::uint32_t i = 0; i < lighting::kMaxLights; ++i) {
            input.push_back(point(static_cast<float>(i)));
        }
        const LightSet set = prepare_lights(input);
        CHECK(set.lights.size() == lighting::kMaxLights);
        CHECK(set.ignored_punctual == 1);
        CHECK_FALSE(set.has_sun);
    }
}

TEST_CASE("fit_shadow_cascades covers each camera slice and ends at the far plane",
          "[scene_renderer]") {
    core::Camera camera;
    camera.position = core::Vec3{0.0F, 3.5F, 8.0F};
    camera.target = core::Vec3{0.0F, 0.0F, 0.0F};
    camera.near_plane = 0.1F;
    camera.far_plane = 40.0F;
    camera.aspect = 16.0F / 9.0F;
    const core::Vec3 sun{-0.3F, -0.8F, -0.4F};

    const auto cascades = fit_shadow_cascades(camera, sun);

    float previous_far = camera.near_plane;
    for (std::uint32_t i = 0; i < shadows::kCascadeCount; ++i) {
        CHECK(cascades[i].far_split_depth > previous_far);
        previous_far = cascades[i].far_split_depth;
    }
    CHECK(cascades.back().far_split_depth == Approx(camera.far_plane));

    // Every corner of the slice's camera frustum lands inside the cascade's clip volume.
    for (std::uint32_t i = 0; i < shadows::kCascadeCount; ++i) {
        const float slice_near = (i == 0) ? camera.near_plane : cascades[i - 1].far_split_depth;
        const auto corners =
            shadows::compute_frustum_corners(camera, slice_near, cascades[i].far_split_depth);
        core::Mat4 view_projection{1.0F};
        for (int column = 0; column < 4; ++column) {
            for (int row = 0; row < 4; ++row) {
                view_projection[column][row] = cascades[i].view_projection[column * 4 + row];
            }
        }
        for (const core::Vec3& corner : corners) {
            const glm::vec4 clip = view_projection * glm::vec4(corner, 1.0F);
            const glm::vec3 ndc = glm::vec3(clip) / clip.w;
            CHECK(std::abs(ndc.x) <= 1.001F);
            CHECK(std::abs(ndc.y) <= 1.001F);
            CHECK(ndc.z >= -0.001F);
            CHECK(ndc.z <= 1.001F);
        }
    }
}

TEST_CASE("fit_shadow_cascades follows the camera aspect it is given", "[scene_renderer]") {
    core::Camera wide;
    wide.aspect = 2.0F;
    core::Camera tall = wide;
    tall.aspect = 0.5F;
    const core::Vec3 sun{0.2F, -1.0F, 0.1F};

    const auto wide_cascades = fit_shadow_cascades(wide, sun);
    const auto tall_cascades = fit_shadow_cascades(tall, sun);

    // The splits depend on near/far only; the light-space fit depends on the frustum shape.
    CHECK(wide_cascades[1].far_split_depth == Approx(tall_cascades[1].far_split_depth));
    bool differs = false;
    for (int i = 0; i < 16; ++i) {
        differs =
            differs || wide_cascades[2].view_projection[i] != tall_cascades[2].view_projection[i];
    }
    CHECK(differs);
}

namespace {

Draw drawable(std::uint32_t entity, const core::Mat4& model) {
    Draw draw;
    draw.position_buffer = rhi::BufferHandle{.id = 1};
    draw.attribute_buffer = rhi::BufferHandle{.id = 2};
    draw.index_buffer = rhi::BufferHandle{.id = 3};
    draw.index_count = 6;
    draw.entity_index = entity;
    draw.entity_generation = entity + 100;
    draw.model = model;
    return draw;
}

} // namespace

TEST_CASE("plan_draws keeps draws and instances parallel and skips undrawable meshes",
          "[scene_renderer]") {
    const core::Mat4 identity{1.0F};
    const core::Mat4 mirror = glm::scale(identity, core::Vec3{-1.0F, 1.0F, 1.0F});

    std::vector<Draw> input = {
        drawable(0, identity), drawable(1, mirror),   drawable(2, identity),
        drawable(3, mirror),   drawable(4, identity),
    };
    input[1].attribute_buffer = {}; // first clockwise draw: no attribute stream, not drawn
    input[2].index_count = 0;       // nothing to draw
    input[4].position_buffer = {};

    const DrawPlan plan = plan_draws(input);

    REQUIRE(plan.draws.size() == 2);
    REQUIRE(plan.instances.size() == plan.draws.size());
    CHECK(plan.skipped == 3);
    // Counter-clockwise group (entity 0), then the clockwise group (entity 3).
    CHECK(plan.draws[0].entity_index == 0);
    CHECK(plan.draws[1].entity_index == 3);
    CHECK(plan.clockwise_begin == 1);
    // instances[i] describes draws[i] (the draw is selected with first_instance = i).
    for (std::size_t i = 0; i < plan.draws.size(); ++i) {
        CHECK(plan.instances[i].entity_index == plan.draws[i].entity_index);
        CHECK(plan.instances[i].entity_generation == plan.draws[i].entity_generation);
    }
    CHECK(plan.instances[1].model[0] == Approx(-1.0F)); // the mirrored model travels with its draw
}

namespace {

// A unit box moved by `model`.
Draw boxed(const core::Mat4& model) {
    Draw draw = drawable(0, model);
    draw.bounds = {.min = core::Vec3{-0.5F}, .max = core::Vec3{0.5F}, .valid = true};
    return draw;
}

Draw boxed_at(const core::Vec3& position) {
    return boxed(glm::translate(core::Mat4{1.0F}, position));
}

// An orthographic cascade of [-10, 10] in x and y, and of [0, 1] in z.
shadows::ShadowCascadeData box_cascade() {
    shadows::ShadowCascadeData cascade{};
    cascade.view_projection[0] = 0.1F;
    cascade.view_projection[5] = 0.1F;
    cascade.view_projection[10] = 1.0F;
    cascade.view_projection[15] = 1.0F;
    return cascade;
}

} // namespace

TEST_CASE("cull_draws keeps what the camera sees", "[scene_renderer][culling]") {
    const core::Camera camera{}; // at z = 3, looking down -z to z = -97
    const auto seen = [&](const Draw& draw) {
        const DrawCulling culling = cull_draws(std::span(&draw, 1), camera, {});
        REQUIRE(culling.views.size() == 1);
        CHECK(culling.drawn + culling.culled == 1);
        CHECK(culling.shadow_drawn + culling.shadow_culled == 0); // no cascades
        CHECK((culling.views[0] == kCameraView) == (culling.drawn == 1));
        return culling.drawn == 1;
    };
    CHECK(seen(boxed_at({0.0F, 0.0F, 0.0F})));
    CHECK_FALSE(seen(boxed_at({0.0F, 0.0F, 10.0F}))); // behind it
    CHECK_FALSE(seen(boxed_at({50.0F, 0.0F, 0.0F})));
    CHECK_FALSE(seen(boxed_at({0.0F, -50.0F, 0.0F})));
    CHECK(seen(boxed_at({0.0F, 0.0F, 3.0F})));    // around the camera
    CHECK(seen(boxed_at({0.0F, 0.0F, -97.25F}))); // across the far plane
    CHECK_FALSE(seen(boxed_at({0.0F, 0.0F, -98.0F})));

    // The model's rotation and scale move the bounds: a long box beside the view reaches into it.
    const core::Mat4 beside = glm::translate(core::Mat4{1.0F}, core::Vec3{20.0F, 0.0F, 0.0F});
    const core::Vec3 stretch{60.0F, 1.0F, 1.0F};
    const core::Vec3 up{0.0F, 1.0F, 0.0F};
    CHECK(seen(boxed(glm::scale(beside, stretch))));
    CHECK_FALSE(seen(boxed(glm::scale(
        glm::rotate(beside, glm::radians(90.0F), core::Vec3{0.0F, 0.0F, 1.0F}), stretch))));
    CHECK(seen(boxed(glm::scale(glm::rotate(beside, glm::radians(180.0F), up),
                                core::Vec3{-60.0F, 1.0F, 1.0F})))); // mirrored

    // Never culled on a guess.
    Draw unknown = boxed_at({0.0F, 0.0F, 10.0F});
    unknown.bounds.valid = false;
    CHECK(seen(unknown));
    CHECK(seen(boxed_at({std::numeric_limits<float>::quiet_NaN(), 0.0F, 10.0F})));
}

TEST_CASE("cull_draws keeps the casters of each cascade, whatever their depth",
          "[scene_renderer][culling][shadows]") {
    const core::Camera camera{};
    shadows::ShadowCascadeData beside = box_cascade();
    beside.view_projection[12] = -4.0F; // [30, 50] in x
    const std::vector<shadows::ShadowCascadeData> cascades{box_cascade(), beside};

    std::vector<Draw> draws{
        boxed_at({0.0F, 0.0F, 0.0F}),   boxed_at({40.0F, 0.0F, 0.0F}),
        boxed_at({10.25F, 0.0F, 0.0F}), boxed_at({0.0F, 0.0F, -500.0F}),
        boxed_at({0.0F, 0.0F, 500.0F}), boxed_at({0.0F, 20.0F, 0.0F}),
        boxed_at({0.0F, 0.0F, 0.0F}),
    };
    draws.back().casts_shadow = false;

    const DrawCulling culling = cull_draws(draws, camera, cascades);
    const std::uint32_t first = cascade_view(0);
    const std::uint32_t second = cascade_view(1);
    CHECK(culling.views ==
          std::vector<std::uint32_t>{kCameraView | first, // in view and in the first cascade
                                     second,              // beside the view: it only casts
                                     first,               // across the cascade's edge
                                     first,               // past the cascade's depth, either way
                                     first,
                                     0U,            // above everything
                                     kCameraView}); // casts nothing
    CHECK(culling.drawn == 2);
    CHECK(culling.culled == 5);
    CHECK(culling.shadow_drawn == 5);
    CHECK(culling.shadow_culled == 7); // six casters, two cascades
}

TEST_CASE("plan_draws handles empty, all-skipped and single-variant input", "[scene_renderer]") {
    const core::Mat4 identity{1.0F};
    const core::Mat4 mirror = glm::scale(identity, core::Vec3{1.0F, -1.0F, 1.0F});

    const DrawPlan empty = plan_draws({});
    CHECK(empty.draws.empty());
    CHECK(empty.instances.empty());
    CHECK(empty.clockwise_begin == 0);
    CHECK(empty.skipped == 0);

    std::vector<Draw> unusable = {drawable(0, identity), drawable(1, mirror)};
    unusable[0].index_buffer = {};
    unusable[1].index_count = 0;
    const DrawPlan none = plan_draws(unusable);
    CHECK(none.draws.empty());
    CHECK(none.clockwise_begin == 0);
    CHECK(none.skipped == 2);

    const DrawPlan only_ccw =
        plan_draws(std::vector<Draw>{drawable(0, identity), drawable(1, identity)});
    CHECK(only_ccw.draws.size() == 2);
    CHECK(only_ccw.clockwise_begin == 2);

    const DrawPlan only_cw =
        plan_draws(std::vector<Draw>{drawable(0, mirror), drawable(1, mirror)});
    CHECK(only_cw.draws.size() == 2);
    CHECK(only_cw.clockwise_begin == 0);
}

TEST_CASE("lit_variant encodes winding, double-sidedness and the alpha mask",
          "[scene_renderer][foliage]") {
    // 0038:T001 (ADR-0037 section 2): opaque single-sided draws keep variants 0 (counter-clockwise)
    // and 4 (clockwise); the counter-clockwise variants precede the clockwise ones.
    const core::Mat4 identity{1.0F};
    const core::Mat4 mirror = glm::scale(identity, core::Vec3{1.0F, -1.0F, 1.0F});
    for (std::size_t expected = 0; expected < kLitVariantCount; ++expected) {
        Draw draw = drawable(0, (expected & 4U) != 0U ? mirror : identity);
        draw.double_sided = (expected & 2U) != 0U;
        draw.alpha_masked = (expected & 1U) != 0U;
        CAPTURE(expected);
        CHECK(lit_variant(draw) == expected);
        CHECK(lit_variant_winding(expected) == winding_variant(draw.model));
        CHECK(lit_variant_double_sided(expected) == draw.double_sided);
        CHECK(lit_variant_alpha_masked(expected) == draw.alpha_masked);
    }
}

TEST_CASE("plan_draws groups draws by lit variant in a stable order", "[scene_renderer][foliage]") {
    const core::Mat4 identity{1.0F};
    const core::Mat4 mirror = glm::scale(identity, core::Vec3{1.0F, -1.0F, 1.0F});
    std::vector<Draw> input = {
        drawable(0, identity), drawable(1, identity), drawable(2, mirror),
        drawable(3, identity), drawable(4, identity), drawable(5, mirror),
    };
    input[0].alpha_masked = true; // variant 1
    input[1].alpha_masked = true; // variant 1
    input[2].alpha_masked = true; // variant 5 (mirrored)
    input[3].double_sided = true; // variant 2
    input[4].alpha_masked = true; // variant 3
    input[4].double_sided = true;
    // entity 5: mirrored, opaque, single-sided: variant 4
    const DrawPlan plan = plan_draws(input);

    REQUIRE(plan.draws.size() == input.size());
    // Variant order 1 (entities 0, 1), 2 (3), 3 (4), 4 (5), 5 (2); input order inside a variant.
    const std::vector<std::uint32_t> expected_entities = {0, 1, 3, 4, 5, 2};
    for (std::size_t i = 0; i < plan.draws.size(); ++i) {
        CAPTURE(i);
        CHECK(plan.draws[i].entity_index == expected_entities[i]);
        CHECK(plan.instances[i].entity_index == expected_entities[i]);
    }
    const std::array<std::size_t, kLitVariantCount + 1> expected_begin = {0, 0, 2, 3, 4,
                                                                          5, 6, 6, 6};
    CHECK(plan.variant_begin == expected_begin);
    // The clockwise group still starts where variant 4 does.
    CHECK(plan.clockwise_begin == plan.variant_begin[4]);
    // The render state travels with the draw.
    CHECK(plan.draws[0].alpha_masked);
    CHECK(plan.draws[3].double_sided);
    CHECK(plan.draws[3].alpha_masked);
}

TEST_CASE("the renderer's attribute stream layout is the imported mesh attribute vertex",
          "[scene_renderer][layout]") {
    // scene_renderer does not depend on assets, so its constants are pinned here against the
    // struct every producer fills (importer, built-in cube, markers, lighting_demo).
    CHECK(kAttributeStride == sizeof(assets::MeshAttributeVertex));
    CHECK(kAttributeUvOffset == offsetof(assets::MeshAttributeVertex, uv));
    CHECK(kAttributeTangentOffset == offsetof(assets::MeshAttributeVertex, tangent));
    CHECK(kAttributeTangentOffset + (4 * sizeof(float)) == kAttributeStride);
}

// 0037:T003d (ADR-0036): the reverse-Z projection, the cascades over the shadow distance, and the
// cluster and background-fog ranges kept off the long far plane.
TEST_CASE("perspective_reverse_z maps the near plane to depth 1 and the far plane to 0",
          "[scene_renderer][view_range]") {
    constexpr float kFov = 1.0471976F; // 60 degrees
    constexpr float kNear = 0.1F;
    constexpr float kFar = 5000.0F;
    const core::Mat4 reverse = core::perspective_reverse_z(kFov, 1.5F, kNear, kFar);
    const core::Mat4 standard = core::perspective(kFov, 1.5F, kNear, kFar);
    const auto depth = [](const core::Mat4& projection, float distance) {
        const glm::vec4 clip = projection * glm::vec4(0.3F, -0.2F, -distance, 1.0F);
        return clip.z / clip.w;
    };
    CHECK(depth(reverse, kNear) == Approx(1.0F).margin(1e-6));
    CHECK(depth(reverse, kFar) == Approx(0.0F).margin(1e-6));
    // Decreasing with distance; the same screen position (x, y, w) as the standard projection.
    CHECK(depth(reverse, 10.0F) > depth(reverse, 11.0F));
    const glm::vec4 point{1.5F, -0.7F, -42.0F, 1.0F};
    const glm::vec4 reverse_clip = reverse * point;
    const glm::vec4 standard_clip = standard * point;
    CHECK(reverse_clip.x == standard_clip.x);
    CHECK(reverse_clip.y == standard_clip.y);
    CHECK(reverse_clip.w == standard_clip.w);
    // A float depth separates surfaces 1 cm apart at 1 km and at 4 km.
    CHECK(depth(reverse, 1000.0F) > depth(reverse, 1000.01F));
    CHECK(depth(reverse, 4000.0F) > depth(reverse, 4000.01F));

    core::Camera camera;
    camera.position = core::Vec3{3.0F, 4.0F, 5.0F};
    camera.far_plane = kFar;
    const core::Mat4 expected =
        core::perspective_reverse_z(camera.fov_radians, camera.aspect, camera.near_plane, kFar) *
        camera.view();
    const core::Mat4 actual = reverse_z_view_projection(camera);
    for (int column = 0; column < 4; ++column) {
        for (int row = 0; row < 4; ++row) {
            CHECK(actual[column][row] == expected[column][row]);
        }
    }
}

TEST_CASE("the cascades cover the shadow distance, not the whole view",
          "[scene_renderer][view_range]") {
    core::Camera camera;
    camera.position = core::Vec3{0.0F, 20.0F, 60.0F};
    camera.near_plane = 0.1F;
    camera.far_plane = 5000.0F;
    camera.aspect = 16.0F / 9.0F;
    const core::Vec3 sun{-0.3F, -0.8F, -0.4F};

    CHECK(shadow_range_end(camera, kDefaultShadowDistance) == 200.0F);
    CHECK(shadow_range_end(camera, 350.0F) == 350.0F);
    CHECK(shadow_range_end(camera, std::numeric_limits<float>::quiet_NaN()) == 200.0F);
    CHECK(shadow_range_end(camera, 0.0F) == 200.0F);
    core::Camera short_view = camera;
    short_view.far_plane = 40.0F;
    CHECK(shadow_range_end(short_view, kDefaultShadowDistance) == 40.0F);

    const auto cascades = fit_shadow_cascades(camera, sun);
    CHECK(cascades.back().far_split_depth == Approx(200.0F));
    // The first cascade stays about as deep as the editor's was over its former 100 m view
    // (12.8 m with lambda 0.5), so the near shadows keep their resolution.
    CHECK(cascades[0].far_split_depth > 12.0F);
    CHECK(cascades[0].far_split_depth < 14.0F);
    const auto former = shadows::compute_cascade_splits<shadows::kCascadeCount>(0.1F, 100.0F, 0.5F);
    CHECK(former[0] == Approx(12.8F).margin(0.1F));

    const auto longer = fit_shadow_cascades(camera, sun, 400.0F);
    CHECK(longer.back().far_split_depth == Approx(400.0F));
}

TEST_CASE("the clusters' range follows the point lights and spots, not the far plane",
          "[scene_renderer][view_range]") {
    core::Camera camera;
    camera.position = core::Vec3{0.0F, 0.0F, 0.0F};
    camera.far_plane = 5000.0F;

    CHECK(cluster_range(camera, {}) == kMinClusterRange);
    std::vector<lighting::LightData> lights{directional(1.0F), point(10.0F)};
    lights[1].range = 5.0F;
    CHECK(cluster_range(camera, lights) == kMinClusterRange);
    // A point light 300 m away with a 20 m range reaches 320 m.
    lights.push_back(point(300.0F));
    lights.back().range = 20.0F;
    CHECK(cluster_range(camera, lights) == Approx(320.0F));
    lights.back().type = static_cast<std::uint32_t>(lighting::LightType::Spot);
    CHECK(cluster_range(camera, lights) == Approx(320.0F));
    // Never past the far plane.
    camera.far_plane = 250.0F;
    CHECK(cluster_range(camera, lights) == 250.0F);
    camera.far_plane = 40.0F;
    CHECK(cluster_range(camera, {}) == 40.0F);
}

TEST_CASE("the background fog distance is the caller's or the far plane",
          "[scene_renderer][view_range]") {
    core::Camera camera;
    camera.far_plane = 200.0F;
    CHECK(background_fog_distance(camera, 0.0F) == 200.0F);
    CHECK(background_fog_distance(camera, -3.0F) == 200.0F);
    CHECK(background_fog_distance(camera, std::numeric_limits<float>::infinity()) == 200.0F);
    CHECK(background_fog_distance(camera, 100.0F) == 100.0F);
}
