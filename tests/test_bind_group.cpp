// ADR-0043 Decision 2. Real descriptor sets are exercised in test_gpu_bind_group.cpp.
#include <aurore/rhi/bind_group.hpp>
#include <aurore/rhi/bindless_members.hpp>
#include <aurore/shader_system/shader_compiler.hpp>

#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

#include "counting_device.hpp"

using namespace aurore::rhi;

namespace {

constexpr ImageUsage kStorageUsage = ImageUsage::Sampled | ImageUsage::Storage;

// A tiny world of images and buffers for the pure validation: id -> what the device would report.
class World {
public:
    ImageHandle add_image(BoundImageInfo info) {
        const ImageHandle handle{.id = next_++};
        images_[handle.id] = info;
        return handle;
    }
    BufferHandle add_buffer(BoundBufferInfo info) {
        const BufferHandle handle{.id = next_++};
        buffers_[handle.id] = info;
        return handle;
    }
    [[nodiscard]] std::string error(const std::vector<BindGroupLayoutEntry>& entries,
                                    const std::vector<BindGroupResource>& resources,
                                    std::size_t alignment = 256) const {
        return bind_group_error(
            {.name = "pass", .set = 0, .entries = entries}, resources,
            [this](ImageHandle handle) -> std::optional<BoundImageInfo> {
                const auto it = images_.find(handle.id);
                return it != images_.end() ? std::optional{it->second} : std::nullopt;
            },
            [this](BufferHandle handle) -> std::optional<BoundBufferInfo> {
                const auto it = buffers_.find(handle.id);
                return it != buffers_.end() ? std::optional{it->second} : std::nullopt;
            },
            alignment);
    }

private:
    std::uint64_t next_ = 1;
    std::map<std::uint64_t, BoundImageInfo> images_;
    std::map<std::uint64_t, BoundBufferInfo> buffers_;
};

BindGroupLayout block(const char* name, std::uint32_t set) {
    return {.name = name, .set = set, .entries = {{"field", 0, BindingKind::StorageBuffer}}};
}

} // namespace

TEST_CASE("The stages of a pipeline share identical blocks and refuse conflicting ones",
          "[rhi][bind_group]") {
    const ShaderBindings vertex{.groups = {block("view", 0)}, .bindless_set = std::nullopt};
    ShaderBindings pipeline;
    CHECK(add_stage_bindings(pipeline, vertex).empty());
    CHECK(add_stage_bindings(
              pipeline, {.groups = {block("view", 0), block("material", 2)}, .bindless_set = 1})
              .empty());
    CHECK(pipeline.groups.size() == 2);
    CHECK(pipeline.bindless_set == 1U);
    REQUIRE(pipeline.find("material") != nullptr);
    CHECK(pipeline.find("material")->set == 2);
    CHECK(pipeline.find("pass") == nullptr);
    CHECK(pipeline.uses_set(1));
    CHECK_FALSE(pipeline.uses_set(3));
    // The same table again is the same table.
    CHECK(add_stage_bindings(pipeline, {.groups = {}, .bindless_set = 1}).empty());

    const auto refused = [&](const ShaderBindings& stage) {
        ShaderBindings copy = pipeline;
        return !add_stage_bindings(copy, stage).empty();
    };
    BindGroupLayout changed = block("view", 0);
    changed.entries[0].kind = BindingKind::ReadOnlyBuffer;
    CHECK(refused({.groups = {changed}, .bindless_set = std::nullopt}));
    CHECK(refused({.groups = {block("view", 3)}, .bindless_set = std::nullopt}));
    CHECK(refused({.groups = {block("pass", 2)}, .bindless_set = std::nullopt})); // material's set
    CHECK(refused({.groups = {block("pass", 1)}, .bindless_set = std::nullopt})); // the table's set
    CHECK(refused({.groups = {block("pass", kMaxBoundSets)}, .bindless_set = std::nullopt}));
    CHECK(refused({.groups = {}, .bindless_set = 3}));
    ShaderBindings other = vertex;
    CHECK_FALSE(add_stage_bindings(other, {.groups = {}, .bindless_set = 0}).empty());
    CHECK_FALSE(add_stage_bindings(other, {.groups = {}, .bindless_set = kMaxBoundSets}).empty());

    // Three blocks and the table fit, a fourth block does not.
    CHECK_FALSE(refused({.groups = {block("pass", 3)}, .bindless_set = std::nullopt}));
    ShaderBindings four;
    CHECK_FALSE(add_stage_bindings(
                    four, {.groups = {block("a", 0), block("b", 1), block("c", 2), block("d", 3)},
                           .bindless_set = std::nullopt})
                    .empty());
}

TEST_CASE("Each Metal stage has its own slots and shares the fields of a block",
          "[rhi][bind_group]") {
    // The push constants of one stage sit where the other has a block, and `view` moves.
    const ShaderBindings vertex{
        .groups = {block("view", 1)}, .bindless_set = std::nullopt, .push_constant_slot = 0};
    const ShaderBindings fragment{.groups = {block("view", 0), block("material", 1)},
                                  .bindless_set = 2,
                                  .push_constant_slot = 3};
    CHECK(stage_slots_error(vertex, fragment).empty());
    CHECK(stage_slots_error(fragment, vertex).empty());
    ShaderBindings sets = vertex;
    CHECK_FALSE(add_stage_bindings(sets, fragment).empty()); // one numbering in Vulkan

    // Three blocks, the table and the push constants pass the four sets of Vulkan.
    const ShaderBindings full{.groups = {block("a", 0), block("b", 1), block("c", 2)},
                              .bindless_set = 4,
                              .push_constant_slot = 3};
    CHECK(stage_slots_error(full).empty());
    ShaderBindings full_sets;
    CHECK_FALSE(add_stage_bindings(full_sets, full).empty());

    BindGroupLayout changed = block("view", 0);
    changed.entries[0].kind = BindingKind::ReadOnlyBuffer;
    CHECK_FALSE(stage_slots_error(vertex, {.groups = {changed}, .bindless_set = {}}).empty());
    const auto refused = [](const ShaderBindings& stage) {
        // As either stage.
        return !stage_slots_error(stage).empty() && !stage_slots_error({}, stage).empty();
    };
    CHECK(refused({.groups = {block("a", 0), block("b", 0)}, .bindless_set = std::nullopt}));
    CHECK(refused({.groups = {block("a", 0)}, .bindless_set = 0}));
    CHECK(refused(
        {.groups = {block("a", 0)}, .bindless_set = std::nullopt, .push_constant_slot = 0}));
    CHECK(refused({.groups = {}, .bindless_set = 1, .push_constant_slot = 1}));
    CHECK_FALSE(refused({.groups = {block("a", kMetalBufferSlots - 1)}, .bindless_set = {}}));
    CHECK(refused({.groups = {block("a", kMetalBufferSlots)}, .bindless_set = std::nullopt}));
    // The blocks are counted over the pipeline.
    CHECK_FALSE(stage_slots_error(full, {.groups = {block("d", 0)}, .bindless_set = {}}).empty());
    CHECK(stage_slots_error(full, {.groups = {block("c", 0)}, .bindless_set = {}}).empty());
}

TEST_CASE("A group gives every field of the block one value of its kind", "[rhi][bind_group]") {
    World world;
    const ImageHandle image = world.add_image({.usage = kStorageUsage});
    const BufferHandle buffer =
        world.add_buffer({.size = 1024, .usage = BufferUsage::StorageBuffer});
    const std::vector<BindGroupLayoutEntry> layout = {
        {"source", 0, BindingKind::SampledTexture, TextureShape::Texture2D},
        {"clamp", 1, BindingKind::Sampler},
        {"output", 2, BindingKind::StorageBuffer}};
    const BindGroupResource source{"source", SampledTextureView{.image = image}};
    const BindGroupResource clamp{"clamp", StaticSampler::LinearClamp};
    const BindGroupResource output{"output", BufferRange{.buffer = buffer}};

    CHECK(world.error(layout, {source, clamp, output}).empty());
    CHECK(world.error(layout, {output, source, clamp}).empty()); // any order
    CHECK(world.error({}, {}).empty());
    CHECK(world.error(layout, {source, output}) == "'pass.clamp' is not given");
    CHECK(world.error(layout, {source, clamp, output, source}) == "'pass.source' is given twice");
    CHECK(world.error(layout, {source, clamp, output, {"extra", StaticSampler::LinearClamp}}) ==
          "'pass.extra' is not a field of the block");
    CHECK(world.error(layout, {{"source", BufferRange{.buffer = buffer}}, clamp, output}) ==
          "'pass.source' is given a resource of another kind");
    CHECK(world.error(layout, {source, {"clamp", SampledTextureView{.image = image}}, output}) ==
          "'pass.clamp' is given a resource of another kind");
    CHECK(world.error(layout, {source, clamp, {"output", StorageTextureView{.image = image}}}) ==
          "'pass.output' is given a resource of another kind");
    CHECK(world.error({{"target", 0, BindingKind::StorageTexture}},
                      {{"target", SampledTextureView{.image = image}}}) ==
          "'pass.target' is given a resource of another kind");
}

TEST_CASE("A texture field takes a live image of its shape and levels inside it",
          "[rhi][bind_group][volume]") {
    World world;
    const ImageHandle flat = world.add_image({.usage = kStorageUsage, .mip_levels = 6});
    const ImageHandle cube = world.add_image(
        {.cube = true, .usage = kStorageUsage, .mip_levels = 6, .array_layers = kCubeFaceCount});
    const ImageHandle volume = world.add_image({.usage = kStorageUsage, .depth = 16});
    const ImageHandle read_only = world.add_image({.usage = ImageUsage::Sampled});

    // Which of the three images each shape takes, sampled or written.
    const struct {
        TextureShape shape;
        bool flat;
        bool cube;
        bool volume;
    } shapes[] = {{TextureShape::Texture2D, true, false, false},
                  {TextureShape::Texture2DArray, true, true, false},
                  {TextureShape::TextureCube, false, true, false},
                  {TextureShape::Texture3D, false, false, true}};
    for (const auto& expected : shapes) {
        CAPTURE(static_cast<int>(expected.shape));
        const auto takes = [&](ImageHandle image) {
            const bool sampled =
                world
                    .error({{"field", 0, BindingKind::SampledTexture, expected.shape}},
                           {{"field", SampledTextureView{.image = image}}})
                    .empty();
            const bool written =
                world
                    .error({{"field", 0, BindingKind::StorageTexture, expected.shape}},
                           {{"field", StorageTextureView{.image = image}}})
                    .empty();
            CHECK(sampled == written);
            return sampled;
        };
        CHECK(takes(flat) == expected.flat);
        CHECK(takes(cube) == expected.cube);
        CHECK(takes(volume) == expected.volume);
    }

    const auto sampled = [&](SampledTextureView view) {
        return world.error({{"field", 0, BindingKind::SampledTexture, TextureShape::Texture2D}},
                           {{"field", view}});
    };
    CHECK(sampled({.image = flat, .base_mip = 0, .mip_count = 6}).empty());
    CHECK(sampled({.image = flat, .base_mip = 5}).empty());
    CHECK(sampled({.image = read_only}).empty());
    const std::string outside = "'pass.field' names mip levels outside the image";
    CHECK(sampled({.image = flat, .base_mip = 0, .mip_count = 0}) == outside);
    CHECK(sampled({.image = flat, .base_mip = 6}) == outside);
    CHECK(sampled({.image = flat, .base_mip = 5, .mip_count = 2}) == outside);
    CHECK(sampled({.image = flat, .base_mip = 1, .mip_count = 0xFFFFFFFFU}) == outside);
    CHECK(sampled({.image = ImageHandle{.id = 99}}) == "'pass.field' is not a live image");

    // An attachment the renderer samples (0044:T007), such as the shadow map, with one layer per
    // cascade; an attachment made without Sampled usage has no shader view.
    const ImageHandle shadow_map = world.add_image(
        {.usage = ImageUsage::DepthStencilAttachment | ImageUsage::Sampled, .array_layers = 4});
    const ImageHandle attachment =
        world.add_image({.usage = ImageUsage::ColorAttachment, .array_layers = 4});
    const auto layered = [&](ImageHandle image, TextureShape shape) {
        return world.error({{"field", 0, BindingKind::SampledTexture, shape}},
                           {{"field", SampledTextureView{.image = image}}});
    };
    CHECK(layered(shadow_map, TextureShape::Texture2DArray).empty());
    CHECK_FALSE(layered(shadow_map, TextureShape::TextureCube).empty());
    CHECK(layered(attachment, TextureShape::Texture2DArray) ==
          "'pass.field' was not created with Sampled usage");

    const auto written = [&](StorageTextureView view) {
        return world.error({{"field", 0, BindingKind::StorageTexture, TextureShape::Texture2D}},
                           {{"field", view}});
    };
    CHECK(written({.image = flat, .mip = 5}).empty());
    CHECK(written({.image = flat, .mip = 6}) == "'pass.field' names a mip level outside the image");
    CHECK(written({.image = read_only}) == "'pass.field' was not created with Storage usage");
    CHECK(written({.image = ImageHandle{.id = 99}}) == "'pass.field' is not a live image");
}

TEST_CASE("A group cannot sample a mip level it also writes", "[rhi][bind_group]") {
    World world;
    const BoundImageInfo info{
        .cube = true, .usage = kStorageUsage, .mip_levels = 6, .array_layers = kCubeFaceCount};
    const ImageHandle chain = world.add_image(info);
    const ImageHandle other = world.add_image(info);
    const auto error = [&](ImageHandle read, std::uint32_t base_mip, std::uint32_t mip_count) {
        return world.error(
            {{"source", 0, BindingKind::SampledTexture, TextureShape::TextureCube},
             {"target", 1, BindingKind::StorageTexture, TextureShape::Texture2DArray}},
            {{"source", SampledTextureView{read, base_mip, mip_count}},
             {"target", StorageTextureView{.image = chain, .mip = 3}}});
    };
    // One downsample step reads level 2 and writes level 3; only a shared level is a hazard.
    CHECK(error(chain, 2, 1).empty());
    CHECK(error(chain, 4, 2).empty());
    CHECK(error(other, 0, 6).empty());
    const std::string hazard = "'pass.source' samples a mip level the block also writes";
    CHECK(error(chain, 3, 1) == hazard);
    CHECK(error(chain, 0, 6) == hazard);
    CHECK(error(chain, 2, 2) == hazard);
}

TEST_CASE("A buffer field takes a live, aligned StorageBuffer range", "[rhi][bind_group]") {
    World world;
    const BufferHandle buffer =
        world.add_buffer({.size = 1024, .usage = BufferUsage::StorageBuffer});
    const BufferHandle vertices =
        world.add_buffer({.size = 1024, .usage = BufferUsage::VertexBuffer});
    for (const BindingKind kind : {BindingKind::ReadOnlyBuffer, BindingKind::StorageBuffer}) {
        const auto error = [&](BufferRange range, std::size_t alignment = 256) {
            return world.error({{"field", 0, kind}}, {{"field", range}}, alignment);
        };
        CHECK(error({.buffer = buffer}).empty());
        CHECK(error({.buffer = buffer, .offset = 256, .size = 768}).empty());
        CHECK(error({.buffer = buffer, .offset = 768}).empty());
        CHECK(error({.buffer = buffer, .offset = 16}, 16).empty());

        CHECK(error({.buffer = BufferHandle{.id = 99}}) == "'pass.field' is not a live buffer");
        CHECK(error({.buffer = vertices}) ==
              "'pass.field' was not created with StorageBuffer usage");
        const std::string alignment =
            "'pass.field' has an offset that violates the device alignment";
        CHECK(error({.buffer = buffer, .offset = 16}) == alignment);
        CHECK(error({.buffer = buffer}, 0) == alignment);
        const std::string outside = "'pass.field' names a range outside the buffer";
        CHECK(error({.buffer = buffer, .offset = 1024}) == outside);
        CHECK(error({.buffer = buffer, .offset = 256, .size = 769}) == outside);
        // A huge size must not wrap around the end of the buffer.
        CHECK(error({.buffer = buffer, .offset = 256, .size = static_cast<std::size_t>(-1)}) ==
              outside);
    }
}

TEST_CASE("The bindless table's members keep their slots and reuse freed ones first",
          "[rhi][bindless]") {
    BindlessMembers members(3);
    const auto image = [](std::uint64_t id) { return ImageHandle{.id = id}; };
    CHECK(members.add({}) == kInvalidBindlessIndex);
    CHECK(members.add(image(10)) == 0);
    CHECK(members.add(image(11)) == 1);
    CHECK(members.add(image(12)) == 2);
    CHECK(members.add(image(13)) == kInvalidBindlessIndex);
    CHECK(members.size() == 3);
    CHECK(members.free_count() == 0);

    CHECK(members.remove(1));
    CHECK_FALSE(members.remove(1)); // twice: the slot must not be handed out twice
    CHECK_FALSE(members.remove(3));
    CHECK_FALSE(members.at(1).valid());
    CHECK(members.at(2) == image(12));
    CHECK(members.free_count() == 1);
    CHECK(members.add(image(14)) == 1);
    CHECK(members.at(1) == image(14));
    CHECK(members.add(image(15)) == kInvalidBindlessIndex);
    CHECK(members.capacity() == 3);
}

TEST_CASE("The stricter fake checks groups against the pipeline's shader", "[rhi][bind_group]") {
    aurore::test::CountingDevice device;
    const BufferHandle buffer = device.create_buffer(
        {.size = 256, .usage = BufferUsage::StorageBuffer, .memory = MemoryUsage::GpuOnly});
    ComputePipelineDesc desc{};
    desc.compute_shader.bindings.groups = {block("pass", 0)};
    const PipelineHandle compute = device.create_compute_pipeline(desc);
    const PipelineHandle plain = device.create_compute_pipeline({});
    const BindGroupResource field{"field", BufferRange{.buffer = buffer}};

    // Without enabled frames the fake keeps its no-frame behaviour.
    CHECK_FALSE(device.render_frame([](CommandList&) {}));
    device.enable_frames(true);
    const auto record = [&](CommandList& cmd) {
        cmd.bind_pipeline(compute);
        cmd.bind_group(compute, "pass", {field});
        cmd.dispatch(1, 1, 1);
    };
    REQUIRE(device.render_frame(record));
    REQUIRE(device.last_frame().group_binds.size() == 1);
    CHECK(device.last_frame().group_binds[0].pipeline == compute);
    CHECK(device.last_frame().group_binds[0].group == "pass");
    CHECK(device.last_frame().group_binds[0].buffer("field") == buffer);
    REQUIRE(device.run_compute_job(record));
    CHECK(device.job_log().back().group_binds.size() == 1);

    // A frame has no limit of binds.
    device.render_frame([&](CommandList& cmd) {
        for (int i = 0; i < 1000; ++i) {
            cmd.bind_group(compute, "pass", {field});
        }
    });
    CHECK(device.last_frame().group_binds.size() == 1000);

    const auto throws = [&](PipelineHandle pipeline, const char* group,
                            const std::vector<BindGroupResource>& resources) {
        bool threw = false;
        device.render_frame([&](CommandList& cmd) {
            try {
                cmd.bind_group(pipeline, group, resources);
            } catch (const std::invalid_argument&) {
                threw = true;
            }
        });
        return threw && device.last_frame().group_binds.empty();
    };
    CHECK(throws(compute, "pass", {}));
    CHECK(throws(compute, "view", {field}));
    CHECK(throws(plain, "pass", {field}));
    CHECK(throws({}, "pass", {field}));

    // Stages that disagree on a block make no pipeline.
    GraphicsPipelineDesc graphics{};
    graphics.vertex_shader.bindings.groups = {block("view", 0)};
    graphics.fragment_shader.bindings.groups = {block("view", 1)};
    CHECK_THROWS_AS(device.create_graphics_pipeline(graphics), std::invalid_argument);
    device.destroy_buffer(buffer);
}
