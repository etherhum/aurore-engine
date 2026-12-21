#include <aurore/residency/mesh_asset.hpp>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/quaternion.hpp>
#include <limits>
#include <vector>

#include "../editor/model_preview.hpp"

using aurore::assets::MeshAsset;
using aurore::assets::MeshBounds;
using aurore::assets::ModelNode;
using aurore::assets::SubMesh;
using aurore::core::Mat4;
using aurore::core::Vec3;
using aurore::editor::plan_model_preview;
using Catch::Approx;

namespace {

MeshBounds unit_bounds() {
    return MeshBounds{.min = {-1.0F, -1.0F, -1.0F}, .max = {1.0F, 1.0F, 1.0F}, .valid = true};
}

SubMesh sub(std::uint32_t first, std::uint32_t count, MeshBounds b = unit_bounds()) {
    return SubMesh{.first_index = first, .index_count = count, .bounds = b};
}

MeshAsset mesh_with(std::vector<SubMesh> subs) {
    MeshAsset mesh;
    mesh.sub_meshes = std::move(subs);
    return mesh;
}

ModelNode node(std::int32_t parent, std::vector<std::uint32_t> subs) {
    ModelNode n;
    n.parent = parent;
    n.sub_meshes = std::move(subs);
    return n;
}

void require_vec(const Vec3& a, const Vec3& b) {
    REQUIRE(a.x == Approx(b.x).margin(1e-4));
    REQUIRE(a.y == Approx(b.y).margin(1e-4));
    REQUIRE(a.z == Approx(b.z).margin(1e-4));
}

} // namespace

TEST_CASE("a built-in mesh draws its whole range with identity and the mesh bounds",
          "[editor][model_preview]") {
    MeshAsset mesh;
    mesh.index_count = 36;
    mesh.bounds = unit_bounds();
    const auto plan = plan_model_preview(mesh, nullptr);
    REQUIRE(plan.has_value());
    REQUIRE(plan->draws.size() == 1);
    CHECK(plan->draws[0].first_index == 0);
    CHECK(plan->draws[0].index_count == 36);
    CHECK(plan->draws[0].model == Mat4{1.0F});
    require_vec(plan->center, Vec3{0.0F});
    CHECK(plan->radius == Approx(std::sqrt(3.0F)).margin(1e-4));
}

TEST_CASE("a legacy mesh with zero index_count draws nothing", "[editor][model_preview]") {
    MeshAsset mesh;
    mesh.bounds = unit_bounds();
    CHECK_FALSE(plan_model_preview(mesh, nullptr).has_value());
}

TEST_CASE("sub-meshes without nodes draw with identity", "[editor][model_preview]") {
    const MeshAsset mesh = mesh_with(
        {sub(0, 6),
         sub(6, 3,
             MeshBounds{.min = {2.0F, 0.0F, 0.0F}, .max = {4.0F, 1.0F, 1.0F}, .valid = true})});
    const std::vector<ModelNode> none;
    const auto plan = plan_model_preview(mesh, &none);
    REQUIRE(plan.has_value());
    REQUIRE(plan->draws.size() == 2);
    CHECK(plan->draws[1].first_index == 6);
    CHECK(plan->draws[1].index_count == 3);
    CHECK(plan->draws[1].model == Mat4{1.0F});
    require_vec(plan->center, Vec3{1.5F, 0.0F, 0.0F});
}

TEST_CASE("nested nodes compose parent * T * R * S", "[editor][model_preview]") {
    const MeshAsset mesh = mesh_with({sub(0, 6)});
    std::vector<ModelNode> nodes{node(-1, {}), node(0, {0})};
    nodes[0].translation = {10.0F, 0.0F, 0.0F};
    nodes[1].translation = {0.0F, 5.0F, 0.0F};
    nodes[1].rotation = glm::angleAxis(glm::half_pi<float>(), Vec3{0.0F, 0.0F, 1.0F});
    nodes[1].scale = {2.0F, 1.0F, 1.0F};
    const auto plan = plan_model_preview(mesh, &nodes);
    REQUIRE(plan.has_value());
    REQUIRE(plan->draws.size() == 1);
    const Vec3 origin{plan->draws[0].model * glm::vec4(0.0F, 0.0F, 0.0F, 1.0F)};
    require_vec(origin, Vec3{10.0F, 5.0F, 0.0F});
    // Local +x (scaled by 2) is rotated onto +y.
    const Vec3 x_axis{plan->draws[0].model * glm::vec4(1.0F, 0.0F, 0.0F, 1.0F)};
    require_vec(x_axis, Vec3{10.0F, 7.0F, 0.0F});
    // Box: x in [10-1, 10+1], y in [5-2, 5+2], z in [-1, 1].
    require_vec(plan->center, Vec3{10.0F, 5.0F, 0.0F});
    CHECK(plan->radius == Approx(std::sqrt(4.0F + 16.0F + 4.0F) * 0.5F).margin(1e-4));
}

TEST_CASE("a group node contributes only through its children", "[editor][model_preview]") {
    const MeshAsset mesh = mesh_with({sub(0, 6)});
    std::vector<ModelNode> nodes{node(-1, {}), node(0, {0})};
    nodes[0].translation = {0.0F, 0.0F, 3.0F};
    const auto plan = plan_model_preview(mesh, &nodes);
    REQUIRE(plan.has_value());
    REQUIRE(plan->draws.size() == 1);
    require_vec(plan->center, Vec3{0.0F, 0.0F, 3.0F});
}

TEST_CASE("invalid and empty sub-mesh indices are skipped", "[editor][model_preview]") {
    const MeshAsset mesh = mesh_with({sub(0, 6), sub(6, 0)});
    const std::vector<ModelNode> nodes{node(-1, {7, 1, 0})};
    const auto plan = plan_model_preview(mesh, &nodes);
    REQUIRE(plan.has_value());
    REQUIRE(plan->draws.size() == 1);
    CHECK(plan->draws[0].first_index == 0);
}

TEST_CASE("a node with a bad parent drops its subtree", "[editor][model_preview]") {
    const MeshAsset mesh = mesh_with({sub(0, 6), sub(6, 6)});
    std::vector<ModelNode> nodes{node(-1, {0}), node(5, {1}), node(1, {1}), node(1, {1}),
                                 node(3, {1})};
    nodes[4].parent = 4; // self/non-preceding parent
    const auto plan = plan_model_preview(mesh, &nodes);
    REQUIRE(plan.has_value());
    REQUIRE(plan->draws.size() == 1);
    CHECK(plan->draws[0].first_index == 0);
}

TEST_CASE("draw order is node order then sub_meshes order", "[editor][model_preview]") {
    const MeshAsset mesh = mesh_with({sub(0, 3), sub(3, 3), sub(6, 3)});
    const std::vector<ModelNode> nodes{node(-1, {2, 0}), node(-1, {1})};
    const auto plan = plan_model_preview(mesh, &nodes);
    REQUIRE(plan.has_value());
    REQUIRE(plan->draws.size() == 3);
    CHECK(plan->draws[0].first_index == 6);
    CHECK(plan->draws[1].first_index == 0);
    CHECK(plan->draws[2].first_index == 3);
}

TEST_CASE("a mirrored scale still yields a finite box", "[editor][model_preview]") {
    const MeshAsset mesh = mesh_with({sub(0, 6)});
    std::vector<ModelNode> nodes{node(-1, {0})};
    nodes[0].scale = {-2.0F, 1.0F, 1.0F};
    const auto plan = plan_model_preview(mesh, &nodes);
    REQUIRE(plan.has_value());
    require_vec(plan->center, Vec3{0.0F});
    CHECK(plan->radius == Approx(std::sqrt(24.0F) * 0.5F).margin(1e-4));
}

TEST_CASE("nothing drawable yields no plan", "[editor][model_preview]") {
    SECTION("no draws") {
        const MeshAsset mesh = mesh_with({sub(0, 6)});
        const std::vector<ModelNode> nodes{node(-1, {})};
        CHECK_FALSE(plan_model_preview(mesh, &nodes).has_value());
    }
    SECTION("all bounds invalid") {
        const MeshAsset mesh = mesh_with({sub(0, 6, MeshBounds{})});
        CHECK_FALSE(plan_model_preview(mesh, nullptr).has_value());
    }
    SECTION("non-finite transform") {
        const MeshAsset mesh = mesh_with({sub(0, 6)});
        std::vector<ModelNode> nodes{node(-1, {0})};
        nodes[0].translation.x = std::numeric_limits<float>::quiet_NaN();
        CHECK_FALSE(plan_model_preview(mesh, &nodes).has_value());
    }
}
