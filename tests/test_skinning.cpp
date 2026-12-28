// The meshes that a frame moves by their joints (0054:T002), window-free. The shader itself is
// compared with the C++ twin in test_gpu_skinning.cpp.

#include <aurore/assets/mesh_data.hpp>
#include <aurore/gpu_layouts/skinning.hpp>
#include <aurore/rhi/command_list.hpp>
#include <aurore/scene_renderer/scene_renderer.hpp>
#include <aurore/scene_renderer/skinning_logic.hpp>

#include <algorithm>
#include <array>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <glm/gtc/matrix_inverse.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <string>
#include <string_view>
#include <vector>

#include "counting_device.hpp"
#include "fake_rhi.hpp"
#include "view_graph.hpp"

using namespace aurore;
using namespace aurore::scene_renderer;
using Catch::Approx;

namespace {

class PassLog final : public test::FakeCommandListBase {
public:
    std::vector<std::string> labels;
    std::vector<std::uint32_t> dispatches;
    std::vector<rhi::BufferHandle> drawn; // the position buffers bound in "Scene HDR"
    void begin_label(std::string_view name) override {
        labels.emplace_back(name);
    }
    void end_label() noexcept override {}
    void dispatch(std::uint32_t x, std::uint32_t, std::uint32_t) override {
        if (labels.back() == "Skinning") {
            dispatches.push_back(x);
        }
    }
    void bind_vertex_buffers(std::uint32_t first, std::span<const rhi::BufferHandle> buffers,
                             std::span<const std::uint64_t>) override {
        if (first == 0 && labels.back() == "Scene HDR") {
            drawn.push_back(buffers[0]);
        }
    }
};

struct Scene {
    test::CountingDevice device;
    SceneRenderer renderer{device,
                           {.shader_directory = {},
                            .color_format = rhi::Format::R8G8B8A8_SRGB,
                            .light_culling = true}};
    test::ViewGraph view{device};
    std::array<core::Mat4, 2> joints{core::Mat4{1.0F}, core::Mat4{1.0F}};
    Draw draw;
    FrameInput input;

    Scene() {
        draw.position_buffer = device.create_buffer({.size = 1200});
        draw.attribute_buffer = device.create_buffer({.size = 3600});
        draw.index_buffer = device.create_buffer({.size = 12});
        draw.index_count = 3;
        input.render_width = 64;
        input.render_height = 64;
        input.camera.aspect = 1.0F;
    }
    [[nodiscard]] SkinnedMesh mesh(std::uint64_t key) {
        return {.key = key,
                .position_buffer = draw.position_buffer,
                .attribute_buffer = draw.attribute_buffer,
                .weight_buffer = draw.index_buffer,
                .vertex_count = 100,
                .joints = joints};
    }
    PassLog frame(bool prepasses = true) {
        PassLog log;
        renderer.begin_frame(input);
        view.record(renderer, log, {.prepasses = prepasses});
        return log;
    }
};

} // namespace

TEST_CASE("the skinning records are the imported mesh's streams", "[scene_renderer][layout]") {
    CHECK(sizeof(SkinningWeights) == sizeof(assets::MeshSkinVertex));
    CHECK(offsetof(SkinningWeights, weights) == offsetof(assets::MeshSkinVertex, weights));
    CHECK(sizeof(SkinningAttributes) == sizeof(assets::MeshAttributeVertex));
    CHECK(offsetof(SkinningAttributes, uv) == offsetof(assets::MeshAttributeVertex, uv));
    CHECK(offsetof(SkinningAttributes, tangent) == offsetof(assets::MeshAttributeVertex, tangent));
}

TEST_CASE("a moved vertex follows its joints, and its normal an uneven scale", "[scene_renderer]") {
    const core::Mat4 turned =
        glm::scale(glm::rotate(glm::translate(core::Mat4{1.0F}, {1.0F, 2.0F, 3.0F}), 0.7F,
                               glm::normalize(core::Vec3{1.0F, 2.0F, 0.5F})),
                   {1.0F, 3.0F, 0.5F});
    const core::Mat4 shifted = glm::translate(core::Mat4{1.0F}, {0.0F, 4.0F, 0.0F});
    const std::array joints{make_skinning_joint(core::Mat4{1.0F}), make_skinning_joint(turned),
                            make_skinning_joint(shifted), make_skinning_joint(core::Mat4{0.0F})};
    const core::Vec3 position{0.3F, -1.2F, 0.8F};
    const core::Vec3 normal = glm::normalize(core::Vec3{1.0F, 1.0F, -1.0F});
    const core::Vec3 tangent = glm::normalize(core::Vec3{1.0F, -1.0F, 0.0F});

    const auto close = [](const core::Vec3& a, const core::Vec3& b) {
        return glm::length(a - b) < 1e-5F;
    };
    const auto one = [](std::uint32_t joint) {
        SkinningWeights skin{};
        skin.joints = joint;
        skin.weights[0] = 1.0F;
        return skin;
    };
    const MovedVertex moved = move_vertex(joints, one(1), position, normal, tangent);
    CHECK(close(moved.position, core::Vec3(turned * glm::vec4(position, 1.0F))));
    CHECK(close(moved.normal, glm::normalize(glm::inverseTranspose(glm::mat3(turned)) * normal)));
    CHECK(close(moved.tangent, glm::normalize(glm::mat3(turned) * tangent)));

    // The second and the fourth index of a vertex, by a quarter and three quarters.
    SkinningWeights skin{};
    skin.joints = (2U << 8U) | (0U << 24U) | (1U << 16U);
    skin.weights[1] = 0.25F;
    skin.weights[3] = 0.75F;
    CHECK(close(move_vertex(joints, skin, position, normal, tangent).position,
                position + core::Vec3{0.0F, 1.0F, 0.0F}));

    // A joint that a clip shrinks to nothing: finite.
    const MovedVertex gone = move_vertex(joints, one(3), position, normal, tangent);
    CHECK(gone.position == core::Vec3{0.0F});
    CHECK(gone.normal == normal);
}

TEST_CASE("only a frame with a skinned mesh has the skinning pass, before all others",
          "[scene_renderer]") {
    Scene scene;
    const std::array draws{scene.draw};
    scene.input.draws = draws;
    const std::size_t at_rest = scene.device.live_buffers();
    const PassLog still = scene.frame();
    CHECK(std::ranges::count(still.labels, "Skinning") == 0);
    CHECK(scene.renderer.frame_stats().skinned_meshes == 0);
    REQUIRE(still.drawn.size() == 1);
    CHECK(still.drawn[0] == scene.draw.position_buffer);

    // Two poses of one model.
    std::array posed{scene.draw, scene.draw, scene.draw};
    posed[0].skinned = 0;
    posed[1].skinned = 1;
    const std::array meshes{scene.mesh(7), scene.mesh(8)};
    scene.input.draws = posed;
    scene.input.skinned = meshes;
    for (const bool prepasses : {true, false}) { // the unlit view has no prepasses
        CAPTURE(prepasses);
        const PassLog moving = scene.frame(prepasses);
        CHECK(moving.labels.front() == "Skinning");
        CHECK(std::ranges::count(moving.labels, "Skinning") == 1);
        CHECK(moving.dispatches == std::vector<std::uint32_t>{2, 2}); // 100 vertices
        CHECK(scene.renderer.frame_stats().skinned_meshes == 2);
        REQUIRE(moving.drawn.size() == 3);
        CHECK_FALSE(moving.drawn[0] == moving.drawn[1]);
        CHECK_FALSE(moving.drawn[0] == scene.draw.position_buffer);
        CHECK_FALSE(moving.drawn[1] == scene.draw.position_buffer);
        CHECK(moving.drawn[2] == scene.draw.position_buffer); // the third keeps the stored pose
    }
    // The same buffers each frame, and none once nothing moves.
    const std::size_t moving = scene.device.live_buffers();
    scene.frame();
    CHECK(scene.device.live_buffers() == moving);
    scene.input.draws = draws;
    scene.input.skinned = {};
    CHECK(std::ranges::count(scene.frame().labels, "Skinning") == 0);
    CHECK(scene.device.live_buffers() == at_rest + scene.device.frames_in_flight()); // the joints
    CHECK(scene.device.invalid_destroys() == 0);
}

TEST_CASE("a mesh that cannot be moved is drawn as it is stored", "[scene_renderer]") {
    Scene scene;
    std::array draws{scene.draw};
    draws[0].skinned = 0;
    std::array meshes{scene.mesh(1)};
    scene.input.draws = draws;
    SECTION("without weights") {
        meshes[0].weight_buffer = {};
    }
    SECTION("without joints") {
        meshes[0].joints = {};
    }
    SECTION("with too many vertices") {
        meshes[0].vertex_count = kMaxSkinnedVertices + 1;
    }
    SECTION("that the frame does not have") {
        draws[0].skinned = 5;
    }
    SECTION("without memory for its buffers") {
        scene.device.fail_creation_at(scene.device.buffers_created() + 1);
    }
    scene.input.skinned = meshes;
    const PassLog log = scene.frame();
    REQUIRE(log.drawn.size() == 1);
    CHECK(log.drawn[0] == scene.draw.position_buffer);
}
