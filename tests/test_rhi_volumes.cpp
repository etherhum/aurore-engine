// 0035:T001 (ADR-0033 section 2): 3D sampled images, the extended compute-job bindings (volume
// slots and a storage-buffer output), in-frame compute binds and the device-global atmosphere
// bindings, checked on the pure validation, the backend's Vulkan-free binding state, the barrier
// translation and the stricter fake.
#include <aurore/rhi/descriptor.hpp>
#include <aurore/rhi/handles.hpp>
#include <aurore/rhi/sync.hpp>
#include <aurore/rhi/types.hpp>

#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <stdexcept>
#include <string_view>
#include <vector>

#include "../engine/rhi/vulkan/src/vulkan_barriers.hpp"
#include "../engine/rhi/vulkan/src/vulkan_descriptors.hpp"
#include "counting_device.hpp"

using namespace aurore::rhi;

namespace {

std::string_view text(const char* error) {
    return error != nullptr ? std::string_view{error} : std::string_view{};
}

constexpr ImageUsage kStorageUsage = ImageUsage::Sampled | ImageUsage::Storage;

SampledImageDesc volume_desc(std::uint32_t edge, std::uint32_t depth) {
    SampledImageDesc desc{};
    desc.width = edge;
    desc.height = edge;
    desc.depth = depth;
    desc.usage = kStorageUsage;
    return desc;
}

std::string_view image_error(const SampledImageDesc& desc, std::size_t data_bytes = 0) {
    return text(sampled_image_desc_error(desc, data_bytes));
}

// A tiny world of images and buffers for the pure job validation.
class World {
public:
    ImageHandle add_image(ComputeJobImageInfo info) {
        const ImageHandle handle{.id = next_++};
        images_[handle.id] = info;
        return handle;
    }
    BufferHandle add_buffer(ComputeJobBufferInfo info) {
        const BufferHandle handle{.id = next_++};
        buffers_[handle.id] = info;
        return handle;
    }
    [[nodiscard]] std::string_view error(const ComputeJobDesc& desc) const {
        return text(compute_job_desc_error(
            desc,
            [this](ImageHandle handle) -> std::optional<ComputeJobImageInfo> {
                const auto it = images_.find(handle.id);
                return it != images_.end() ? std::optional{it->second} : std::nullopt;
            },
            [this](BufferHandle handle) -> std::optional<ComputeJobBufferInfo> {
                const auto it = buffers_.find(handle.id);
                return it != buffers_.end() ? std::optional{it->second} : std::nullopt;
            }));
    }

private:
    std::uint64_t next_ = 1;
    std::map<std::uint64_t, ComputeJobImageInfo> images_;
    std::map<std::uint64_t, ComputeJobBufferInfo> buffers_;
};

} // namespace

TEST_CASE("A 3D sampled image is one layer, one level and at most kMaxVolumeExtent per edge",
          "[rhi][volume]") {
    CHECK(image_error(volume_desc(32, 32)).empty());
    CHECK(image_error(volume_desc(kMaxVolumeExtent, kMaxVolumeExtent)).empty());
    // A depth of 1 is the plain 2D image and keeps its own (much larger) extent limit.
    SampledImageDesc flat = volume_desc(1024, 1);
    CHECK(image_error(flat).empty());

    CHECK(image_error(volume_desc(32, 0)) == "depth must not be zero");
    CHECK(image_error(volume_desc(32, kMaxVolumeExtent + 1)) ==
          "a 3D image extent exceeds kMaxVolumeExtent");
    CHECK(image_error(volume_desc(kMaxVolumeExtent + 1, 2)) ==
          "a 3D image extent exceeds kMaxVolumeExtent");
    SampledImageDesc layered = volume_desc(8, 8);
    layered.array_layers = 2;
    CHECK(image_error(layered) == "a 3D image needs exactly 1 array layer");
    SampledImageDesc cube = volume_desc(8, 8);
    cube.array_layers = kCubeFaceCount;
    CHECK(image_error(cube) == "a 3D image needs exactly 1 array layer");
    cube.array_layers = 1;
    cube.cube = true;
    // A cube needs six layers and a 3D image one, so a 3D cube is always refused.
    CHECK(!image_error(cube).empty());
    SampledImageDesc mipped = volume_desc(8, 8);
    mipped.mip_levels = 2;
    CHECK(image_error(mipped) == "a 3D image needs exactly 1 mip level");
}

TEST_CASE("kMaxVolumeExtent admits a view-sized froxel volume of any render target",
          "[rhi][volume]") {
    // 0036:T002c (KI-0021): 8-pixel tiles of the largest 2D target fit, with 128 slices.
    STATIC_REQUIRE(kMaxVolumeExtent == 2048);
    STATIC_REQUIRE(kMaxTextureExtent / 8 <= kMaxVolumeExtent);
    SampledImageDesc uhd = volume_desc(480, 128); // a 3840 x 2160 view
    uhd.height = 270;
    CHECK(image_error(uhd).empty());
    SampledImageDesc wide = volume_desc(321, 128); // a 2568 px view, refused at the old 256
    wide.height = 180;
    CHECK(image_error(wide).empty());
    SampledImageDesc largest = volume_desc(kMaxTextureExtent / 8, 128);
    CHECK(image_error(largest).empty());
}

TEST_CASE("3D image data counts every depth slice", "[rhi][volume]") {
    SampledImageDesc desc = volume_desc(4, 8);
    desc.height = 2;
    CHECK(sampled_image_data_bytes(desc) == std::size_t{4} * 2 * 8 * kSampledImageTexelBytes);
    CHECK(image_error(desc, sampled_image_data_bytes(desc)).empty());
    CHECK(!image_error(desc, std::size_t{4} * 2 * kSampledImageTexelBytes).empty());
    // A 2D image is unchanged by the depth factor.
    SampledImageDesc flat{};
    flat.width = 4;
    flat.height = 2;
    CHECK(sampled_image_data_bytes(flat) == std::size_t{4} * 2 * kSampledImageTexelBytes);
}

TEST_CASE("A compute job needs one output of any kind", "[rhi][compute_job][volume]") {
    World world;
    const ImageHandle flat = world.add_image({.usage = kStorageUsage});
    const ImageHandle volume = world.add_image({.usage = kStorageUsage, .depth = 32});
    const BufferHandle buffer =
        world.add_buffer({.size = 1024, .usage = BufferUsage::StorageBuffer});

    CHECK(world.error({}) ==
          "a compute job needs an output (storage, storage_volume or storage_buffer)");
    CHECK(world.error({.storage = {.image = flat}}).empty());
    CHECK(world.error({.storage_volume = {.image = volume}}).empty());
    CHECK(world.error({.storage_buffer = {.buffer = buffer}}).empty());
    CHECK(world
              .error({.storage = {.image = flat},
                      .storage_volume = {.image = volume},
                      .storage_buffer = {.buffer = buffer}})
              .empty());
}

TEST_CASE("Volume slots take 3D images and the 2D slots refuse them",
          "[rhi][compute_job][volume]") {
    World world;
    const ImageHandle flat = world.add_image({.usage = kStorageUsage});
    const ImageHandle cube =
        world.add_image({.cube = true, .usage = kStorageUsage, .array_layers = kCubeFaceCount});
    const ImageHandle volume = world.add_image({.usage = kStorageUsage, .depth = 16});
    const ImageHandle other_volume = world.add_image({.usage = kStorageUsage, .depth = 16});
    const ImageHandle read_only_volume =
        world.add_image({.usage = ImageUsage::Sampled, .depth = 4});
    const ComputeJobStorageOutput flat_out{.image = flat};
    const ComputeJobStorageOutput volume_out{.image = volume};

    CHECK(world.error({.storage = {.image = volume}}) ==
          "the storage output must not be a 3D image");
    CHECK(world.error({.storage_volume = {.image = flat}}) ==
          "the storage volume output is not a 3D image");
    CHECK(world.error({.storage_volume = {.image = read_only_volume}}) ==
          "the storage volume output image was not created with Storage usage");
    CHECK(world.error({.storage_volume = {.image = ImageHandle{.id = 99}}}) ==
          "the storage volume output is not a live sampled image");
    CHECK(world.error({.storage_volume = {.image = volume, .mip = 1}}) ==
          "the storage volume output mip lies outside the image");

    CHECK(world.error({.sampled_array = {.image = volume}, .storage = flat_out}) ==
          "the sampled array input must not be a 3D image");
    CHECK(world.error({.sampled_cube = {.image = volume}, .storage = flat_out}) ==
          "the sampled cube input is not a cube image");
    CHECK(world.error({.sampled_volume = {.image = flat}, .storage_volume = volume_out}) ==
          "the sampled volume input is not a 3D image");
    CHECK(world.error({.storage = flat_out, .sampled_volume = {.image = cube}}) ==
          "the sampled volume input is not a 3D image");
    CHECK(world.error({.storage = flat_out, .sampled_volume = {.image = ImageHandle{.id = 99}}}) ==
          "the sampled volume input is not a live sampled image");
    CHECK(world.error({.storage = flat_out, .sampled_volume = {.image = volume, .mip_count = 2}}) ==
          "the sampled volume input's mip range lies outside the image");

    // A volume read into a 2D output, a volume read into another volume: both fine.
    CHECK(
        world.error({.storage = flat_out, .sampled_volume = {.image = read_only_volume}}).empty());
    CHECK(world.error({.sampled_volume = {.image = other_volume}, .storage_volume = volume_out})
              .empty());
    // One volume cannot be read and written by the same job.
    CHECK(world.error({.sampled_volume = {.image = volume}, .storage_volume = volume_out}) ==
          "the sampled volume input is the storage volume output");
}

TEST_CASE("A storage buffer output is a live, aligned StorageBuffer range",
          "[rhi][compute_job][volume]") {
    World world;
    const BufferHandle buffer =
        world.add_buffer({.size = 1024, .usage = BufferUsage::StorageBuffer});
    const BufferHandle vertices =
        world.add_buffer({.size = 1024, .usage = BufferUsage::VertexBuffer});
    const auto error = [&](ComputeJobBufferOutput output) {
        return world.error({.storage_buffer = output});
    };

    CHECK(error({.buffer = buffer}).empty());
    CHECK(error({.buffer = buffer, .offset = 256, .size = 768}).empty());
    CHECK(error({.buffer = buffer, .offset = 768}).empty());

    CHECK(error({.buffer = BufferHandle{.id = 99}}) ==
          "the storage buffer output is not a live buffer");
    CHECK(error({.buffer = vertices}) ==
          "the storage buffer output was not created with StorageBuffer usage");
    CHECK(error({.buffer = buffer, .offset = 16}) ==
          "the storage buffer output offset is not a multiple of "
          "kComputeJobBufferOffsetAlignment");
    CHECK(error({.buffer = buffer, .offset = 1024}) ==
          "the storage buffer output range lies outside the buffer");
    CHECK(error({.buffer = buffer, .offset = 256, .size = 769}) ==
          "the storage buffer output range lies outside the buffer");
    // A huge size must not wrap around the end of the buffer.
    CHECK(error({.buffer = buffer, .offset = 256, .size = static_cast<std::size_t>(-1)}) ==
          "the storage buffer output range lies outside the buffer");

    // The image-only form describes no buffer, so it refuses a buffer output.
    const auto no_images = [](ImageHandle) { return std::optional<ComputeJobImageInfo>{}; };
    CHECK(text(compute_job_desc_error({.storage_buffer = {.buffer = buffer}}, no_images)) ==
          "the storage buffer output is not a live buffer");
}

TEST_CASE("Compute writes are released to fragment and compute readers", "[rhi][volume]") {
    // A frame's compute pass writes an image and a fragment pass samples it.
    const VkImageMemoryBarrier2 to_fragment = make_image_barrier(
        VK_NULL_HANDLE, ResourceState::ComputeWrite, ResourceState::ShaderReadOnly);
    CHECK(to_fragment.srcStageMask == VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT);
    CHECK(to_fragment.srcAccessMask == VK_ACCESS_2_SHADER_WRITE_BIT);
    CHECK(to_fragment.dstStageMask == VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT);
    CHECK(to_fragment.dstAccessMask == VK_ACCESS_2_SHADER_READ_BIT);
    CHECK(to_fragment.oldLayout == VK_IMAGE_LAYOUT_GENERAL);
    CHECK(to_fragment.newLayout == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);

    // ... or a later compute dispatch samples it.
    const VkImageMemoryBarrier2 to_compute = make_image_barrier(
        VK_NULL_HANDLE, ResourceState::ComputeWrite, ResourceState::ComputeShaderReadOnly);
    CHECK(to_compute.dstStageMask == VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT);
    CHECK(to_compute.dstAccessMask == VK_ACCESS_2_SHADER_READ_BIT);
    CHECK(to_compute.newLayout == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);

    // The next frame rewrites it after the previous frame's fragment reads (write after read).
    const VkImageMemoryBarrier2 rewrite = make_image_barrier(
        VK_NULL_HANDLE, ResourceState::ShaderReadOnly, ResourceState::ComputeWrite);
    CHECK(rewrite.srcStageMask == VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT);
    CHECK(rewrite.dstStageMask == VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT);
    CHECK(rewrite.dstAccessMask == VK_ACCESS_2_SHADER_WRITE_BIT);
    CHECK(rewrite.newLayout == VK_IMAGE_LAYOUT_GENERAL);
    const VkImageMemoryBarrier2 first =
        make_image_barrier(VK_NULL_HANDLE, ResourceState::Undefined, ResourceState::ComputeWrite);
    CHECK(first.oldLayout == VK_IMAGE_LAYOUT_UNDEFINED);
    CHECK(first.dstStageMask == VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT);

    // A 3D image's whole subresource range is mip 0, layer 0.
    CHECK(text(image_subresource_range_error({0, 1, 0, 1}, 1, 1)).empty());
    CHECK(!text(image_subresource_range_error({0, 1, 0, 2}, 1, 1)).empty());
}

TEST_CASE("The atmosphere binding state records the latest request and falls back on destroy",
          "[rhi][atmosphere]") {
    AtmosphereBindingState state;
    CHECK_FALSE(state.dirty());
    const ImageHandle transmittance{.id = 1};
    const ImageHandle sky_view{.id = 2};
    const ImageHandle aerial{.id = 3};

    state.request(
        {.transmittance = transmittance, .sky_view = sky_view, .aerial_perspective = aerial});
    CHECK(state.dirty());
    CHECK(state.images()[0] == transmittance);
    CHECK_FALSE(state.images()[1].valid());
    CHECK(state.images()[2] == sky_view);
    CHECK(state.images()[3] == aerial);
    state.mark_applied();

    // Repeating the same request does not dirty an applied state.
    state.request(
        {.transmittance = transmittance, .sky_view = sky_view, .aerial_perspective = aerial});
    CHECK_FALSE(state.dirty());

    // Destroying a bound image restores its placeholder only.
    CHECK(state.on_destroy(aerial));
    CHECK(state.dirty());
    CHECK_FALSE(state.images()[3].valid());
    CHECK(state.images()[0] == transmittance);
    state.mark_applied();
    CHECK_FALSE(state.on_destroy(ImageHandle{.id = 42}));
    CHECK_FALSE(state.dirty());

    // A null request restores every placeholder.
    state.request({});
    CHECK(state.dirty());
    for (const ImageHandle image : state.images()) {
        CHECK_FALSE(image.valid());
    }
}

TEST_CASE("The stricter fake binds the atmosphere like the backend", "[rhi][atmosphere]") {
    aurore::test::CountingDevice device;
    SampledImageDesc flat_desc{};
    flat_desc.width = 64;
    flat_desc.height = 16;
    flat_desc.usage = kStorageUsage;
    const ImageHandle flat = device.create_sampled_image(flat_desc, {});
    const ImageHandle volume = device.create_sampled_image(volume_desc(32, 32), {});
    SampledImageDesc cube_desc{};
    cube_desc.width = 4;
    cube_desc.height = 4;
    cube_desc.array_layers = kCubeFaceCount;
    cube_desc.cube = true;
    const ImageHandle cube = device.create_sampled_image(cube_desc, {});
    REQUIRE(flat.valid());
    REQUIRE(volume.valid());
    REQUIRE(cube.valid());

    device.bind_atmosphere({.sky_view = flat, .aerial_perspective = volume});
    CHECK(device.atmosphere_binds() == 1);
    CHECK(device.bound_atmosphere().sky_view == flat);
    CHECK(device.bound_atmosphere().aerial_perspective == volume);
    CHECK_FALSE(device.bound_atmosphere().transmittance.valid());

    // A wrong shape anywhere refuses the whole call and keeps the previous binding.
    device.bind_atmosphere({.transmittance = flat, .aerial_perspective = flat});
    device.bind_atmosphere({.transmittance = volume});
    device.bind_atmosphere({.multi_scattering = cube});
    device.bind_atmosphere({.sky_view = ImageHandle{.id = 999}});
    CHECK(device.rejected_atmosphere_binds() == 4);
    CHECK(device.atmosphere_binds() == 1);
    CHECK(device.bound_atmosphere().sky_view == flat);

    // Destroying a bound image restores its placeholder; a null set restores all of them.
    device.destroy_image(volume);
    CHECK_FALSE(device.bound_atmosphere().aerial_perspective.valid());
    CHECK(device.bound_atmosphere().sky_view == flat);
    device.bind_atmosphere({});
    CHECK_FALSE(device.bound_atmosphere().sky_view.valid());
    device.destroy_image(flat);
    device.destroy_image(cube);
    CHECK(device.invalid_destroys() == 0);
}

TEST_CASE("The atmosphere record is binding 14 of set 0 and nine 16-byte rows",
          "[rhi][atmosphere]") {
    STATIC_CHECK(kAtmosphereParamsDescriptorSet == 0);
    STATIC_CHECK(kAtmosphereParamsDescriptorBinding == 14);
    STATIC_CHECK(kAtmosphereParamsSize == 144);
    STATIC_CHECK(kAtmosphereParamsSize % 16 == 0);
    const std::vector<std::uint32_t> other_set0_bindings{
        kBindlessDescriptorBinding,
        kMaterialBufferDescriptorBinding,
        kLightBufferDescriptorBinding,
        kClusterRangeBufferDescriptorBinding,
        kLightIndexListBufferDescriptorBinding,
        kShadowCascadeBufferDescriptorBinding,
        kShadowMapArrayDescriptorBinding,
        kEnvironmentSpecularDescriptorBinding,
        kEnvironmentBrdfLookupDescriptorBinding,
        kEnvironmentParamsDescriptorBinding,
        kAtmosphereTransmittanceDescriptorBinding,
        kAtmosphereMultiScatteringDescriptorBinding,
        kAtmosphereSkyViewDescriptorBinding,
        kAtmosphereAerialPerspectiveDescriptorBinding};
    for (const std::uint32_t binding : other_set0_bindings) {
        CHECK(binding != kAtmosphereParamsDescriptorBinding);
    }
}

TEST_CASE("The stricter fake uploads the atmosphere record like the environment record",
          "[rhi][atmosphere]") {
    aurore::test::CountingDevice device;
    CHECK(device.atmosphere_uploads() == 0);
    CHECK(device.atmosphere_bytes().empty());

    // A wrong size is a programming error and changes nothing.
    const std::vector<std::byte> short_record(kAtmosphereParamsSize - 16, std::byte{1});
    CHECK_THROWS_AS(device.update_atmosphere(short_record.data(), short_record.size()),
                    std::runtime_error);
    const std::vector<std::byte> environment_sized(kEnvironmentParamsSize, std::byte{1});
    CHECK_THROWS_AS(device.update_atmosphere(environment_sized.data(), environment_sized.size()),
                    std::runtime_error);
    CHECK(device.atmosphere_uploads() == 0);

    // Each valid call is counted; the last record wins.
    std::vector<std::byte> record(kAtmosphereParamsSize, std::byte{0});
    device.update_atmosphere(record.data(), record.size());
    record.front() = std::byte{0x11};
    record.back() = std::byte{0x22};
    device.update_atmosphere(record.data(), record.size());
    CHECK(device.atmosphere_uploads() == 2);
    REQUIRE(device.atmosphere_bytes().size() == kAtmosphereParamsSize);
    CHECK(device.atmosphere_bytes().front() == 0x11);
    CHECK(device.atmosphere_bytes().back() == 0x22);
    // The environment record is untouched.
    CHECK(device.environment_uploads() == 0);
}

TEST_CASE("The stricter fake binds the environment diffuse source like the backend",
          "[rhi][environment]") {
    // The nine diffuse coefficients lead the environment record (0035:T002b).
    STATIC_CHECK(kEnvironmentDiffuseShSize == 9 * 16);
    STATIC_CHECK(kEnvironmentDiffuseShSize <= kEnvironmentParamsSize);

    aurore::test::CountingDevice device;
    const BufferHandle storage = device.create_buffer(
        {.size = 2 * kEnvironmentDiffuseShSize, .usage = BufferUsage::StorageBuffer});
    const BufferHandle uniform = device.create_buffer(
        {.size = 2 * kEnvironmentDiffuseShSize, .usage = BufferUsage::UniformBuffer});
    CHECK_FALSE(device.bound_environment_diffuse().valid());

    device.bind_environment_diffuse(storage, kEnvironmentDiffuseShSize);
    CHECK(device.environment_diffuse_binds() == 1);
    CHECK(device.bound_environment_diffuse() == storage);
    CHECK(device.bound_environment_diffuse_offset() == kEnvironmentDiffuseShSize);

    // Not live, no StorageBuffer usage or too short: refused, the binding is kept.
    device.bind_environment_diffuse(BufferHandle{.id = 999}, 0);
    device.bind_environment_diffuse(uniform, 0);
    device.bind_environment_diffuse(storage, kEnvironmentDiffuseShSize + 16);
    device.bind_environment_diffuse(storage, 4 * kEnvironmentDiffuseShSize);
    CHECK(device.rejected_environment_diffuse_binds() == 4);
    CHECK(device.environment_diffuse_binds() == 1);
    CHECK(device.bound_environment_diffuse() == storage);

    // A null handle unbinds; the latest call wins.
    device.bind_environment_diffuse(BufferHandle{}, 16);
    CHECK_FALSE(device.bound_environment_diffuse().valid());
    CHECK(device.bound_environment_diffuse_offset() == 0);
    device.bind_environment_diffuse(storage, 0);
    CHECK(device.bound_environment_diffuse() == storage);
    CHECK(device.environment_diffuse_binds() == 3);

    // Destroying another buffer keeps the binding; destroying the bound one unbinds it.
    device.destroy_buffer(uniform);
    CHECK(device.bound_environment_diffuse() == storage);
    device.destroy_buffer(storage);
    CHECK_FALSE(device.bound_environment_diffuse().valid());
    device.bind_environment_diffuse(storage, 0);
    CHECK(device.rejected_environment_diffuse_binds() == 5);
    CHECK(device.invalid_destroys() == 0);
    // The CPU record path is untouched.
    CHECK(device.environment_uploads() == 0);
}

TEST_CASE("A job orders its buffer rewrite after earlier frames' copies", "[rhi][environment]") {
    // CommandList::memory_barrier(TransferSrc, ComputeWrite): the copies that read the buffer at
    // earlier frame starts finish before the job's compute shader writes it (write after read).
    const VkMemoryBarrier2 barrier =
        make_memory_barrier(ResourceState::TransferSrc, ResourceState::ComputeWrite);
    CHECK(barrier.srcStageMask == VK_PIPELINE_STAGE_2_TRANSFER_BIT);
    CHECK(barrier.dstStageMask == VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT);
    CHECK(barrier.dstAccessMask == VK_ACCESS_2_SHADER_WRITE_BIT);
}

TEST_CASE("The stricter fake validates and records in-frame compute binds",
          "[rhi][compute_job][volume]") {
    aurore::test::CountingDevice device;
    const ImageHandle volume = device.create_sampled_image(volume_desc(32, 32), {});
    SampledImageDesc flat_desc{};
    flat_desc.width = 64;
    flat_desc.height = 16;
    flat_desc.usage = kStorageUsage;
    const ImageHandle flat = device.create_sampled_image(flat_desc, {});
    const BufferHandle buffer = device.create_buffer(
        {.size = 256, .usage = BufferUsage::StorageBuffer, .memory = MemoryUsage::GpuOnly});
    const PipelineHandle compute = device.create_compute_pipeline({});
    const PipelineHandle graphics = device.create_graphics_pipeline({});

    // Without enabled frames the fake keeps its no-frame behaviour.
    CHECK_FALSE(device.render_frame([](CommandList&) {}));
    device.enable_frames(true);

    const ComputeJobDesc writes{.storage_volume = {.image = volume},
                                .storage_buffer = {.buffer = buffer}};
    CHECK(device.render_frame([&](CommandList& cmd) {
        cmd.transition_image(volume, {0, 1, 0, 1}, ResourceState::Undefined,
                             ResourceState::ComputeWrite);
        cmd.bind_pipeline(compute);
        cmd.bind_compute_resources(compute, writes);
        cmd.dispatch(4, 4, 4);
        cmd.bind_compute_resources(compute, {.storage = {.image = flat}});
        cmd.dispatch(8, 2, 1);
        cmd.transition_image(volume, {0, 1, 0, 1}, ResourceState::ComputeWrite,
                             ResourceState::ShaderReadOnly);
    }));
    REQUIRE(device.last_frame().compute_binds.size() == 2);
    CHECK(device.last_frame().compute_binds[0].pipeline == compute);
    CHECK(device.last_frame().compute_binds[0].resources.storage_volume.image == volume);
    CHECK(device.last_frame().compute_binds[0].resources.storage_buffer.buffer == buffer);
    CHECK(device.last_frame().compute_binds[1].resources.storage.image == flat);
    CHECK(device.last_frame().dispatches == 2);
    CHECK(device.last_frame().transitions.size() == 2);

    // Invalid resources or a graphics pipeline throw std::invalid_argument and record nothing.
    const auto frame_throws = [&](const ComputeJobDesc& desc, PipelineHandle pipeline) {
        bool threw = false;
        device.render_frame([&](CommandList& cmd) {
            try {
                cmd.bind_compute_resources(pipeline, desc);
            } catch (const std::invalid_argument&) {
                threw = true;
            }
        });
        return threw && device.last_frame().compute_binds.empty();
    };
    CHECK(frame_throws({}, compute));
    CHECK(frame_throws({.storage = {.image = volume}}, compute));
    CHECK(frame_throws({.storage_volume = {.image = flat}}, compute));
    CHECK(frame_throws({.storage_buffer = {.buffer = buffer, .offset = 16}}, compute));
    CHECK(frame_throws(writes, graphics));

    // A frame takes at most kMaxComputeBindsPerFrame binds; the next frame starts again.
    bool exhausted = false;
    device.render_frame([&](CommandList& cmd) {
        for (std::uint32_t i = 0; i < kMaxComputeBindsPerFrame; ++i) {
            cmd.bind_compute_resources(compute, writes);
        }
        try {
            cmd.bind_compute_resources(compute, writes);
        } catch (const std::runtime_error&) {
            exhausted = true;
        }
    });
    CHECK(exhausted);
    CHECK(device.last_frame().compute_binds.size() == kMaxComputeBindsPerFrame);
    CHECK(device.render_frame(
        [&](CommandList& cmd) { cmd.bind_compute_resources(compute, writes); }));
    CHECK(device.last_frame().compute_binds.size() == 1);

    // Inside a blocking job the set is the job's: bind_compute_resources is a logic error, and a
    // buffer-only job is a valid job.
    CHECK_THROWS_AS(device.run_compute_job(
                        {.storage_buffer = {.buffer = buffer}},
                        [&](CommandList& cmd) { cmd.bind_compute_resources(compute, writes); }),
                    std::logic_error);
    CHECK(device.run_compute_job({.storage_buffer = {.buffer = buffer}}, [&](CommandList& cmd) {
        cmd.bind_pipeline(compute);
        cmd.dispatch(1, 1, 1);
    }));
    CHECK_FALSE(device.run_compute_job({.storage_buffer = {.buffer = buffer, .size = 512}},
                                       [](CommandList&) {}));
    CHECK(device.last_compute_job_error() ==
          "the storage buffer output range lies outside the buffer");

    device.destroy_buffer(buffer);
    device.destroy_image(volume);
    device.destroy_image(flat);
    CHECK(device.invalid_destroys() == 0);
}
