#include <aurore/rhi/descriptor.hpp>
#include <aurore/rhi/handles.hpp>
#include <aurore/rhi/sync.hpp>
#include <aurore/rhi/types.hpp>

#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <map>
#include <optional>
#include <stdexcept>
#include <string_view>

#include "../engine/rhi/vulkan/src/vulkan_barriers.hpp"
#include "counting_device.hpp"

using namespace aurore::rhi;

namespace {

std::string_view text(const char* error) {
    return error != nullptr ? std::string_view{error} : std::string_view{};
}

// A tiny world of images for the pure job validation: id -> what the device would report.
class Images {
public:
    ImageHandle add(ComputeJobImageInfo info) {
        const ImageHandle handle{.id = next_++};
        infos_[handle.id] = info;
        return handle;
    }
    std::optional<ComputeJobImageInfo> operator()(ImageHandle handle) const {
        const auto it = infos_.find(handle.id);
        return it != infos_.end() ? std::optional{it->second} : std::nullopt;
    }

private:
    std::uint64_t next_ = 1;
    std::map<std::uint64_t, ComputeJobImageInfo> infos_;
};

constexpr ImageUsage kStorageUsage = ImageUsage::Sampled | ImageUsage::Storage;

} // namespace

TEST_CASE("A subresource range must lie inside the image", "[rhi][compute_job]") {
    const auto error = [](ImageSubresourceRange range, std::uint32_t mips, std::uint32_t layers) {
        return text(image_subresource_range_error(range, mips, layers));
    };
    // The whole of a 6-level cube, a middle slice, and the last level / face.
    CHECK(error({0, 6, 0, 6}, 6, 6).empty());
    CHECK(error({2, 3, 1, 4}, 6, 6).empty());
    CHECK(error({5, 1, 5, 1}, 6, 6).empty());

    CHECK(!error({0, 0, 0, 1}, 6, 6).empty());
    CHECK(!error({0, 1, 0, 0}, 6, 6).empty());
    CHECK(!error({6, 1, 0, 1}, 6, 6).empty());
    CHECK(!error({4, 3, 0, 1}, 6, 6).empty());
    CHECK(!error({0, 1, 6, 1}, 6, 6).empty());
    CHECK(!error({0, 1, 3, 4}, 6, 6).empty());
    // A huge base must not wrap around the end of the image.
    CHECK(!error({0xFFFFFFFFU, 2, 0, 1}, 6, 6).empty());
    CHECK(!error({0, 1, 0xFFFFFFFFU, 2}, 6, 6).empty());
}

TEST_CASE("A compute job needs a live storage image with Storage usage", "[rhi][compute_job]") {
    Images images;
    const ImageHandle storage = images.add({.usage = kStorageUsage, .mip_levels = 6});
    const ImageHandle read_only = images.add({.usage = ImageUsage::Sampled, .mip_levels = 6});
    const auto error = [&](ComputeJobDesc desc) {
        return text(compute_job_desc_error(desc, images));
    };

    CHECK(error({.storage = {.image = storage, .mip = 5}}).empty());
    // No output at all, an unknown image, an image without Storage usage, a missing mip.
    CHECK(!error({}).empty());
    CHECK(!error({.storage = {.image = ImageHandle{.id = 99}}}).empty());
    CHECK(!error({.storage = {.image = read_only}}).empty());
    CHECK(!error({.storage = {.image = storage, .mip = 6}}).empty());
}

TEST_CASE("Compute job sampled inputs are checked against the image they name",
          "[rhi][compute_job]") {
    Images images;
    const ImageHandle cube = images.add(
        {.cube = true, .usage = kStorageUsage, .mip_levels = 6, .array_layers = kCubeFaceCount});
    const ImageHandle flat = images.add({.usage = ImageUsage::Sampled, .mip_levels = 1});
    const ImageHandle out = images.add({.usage = kStorageUsage, .mip_levels = 6});
    const auto error = [&](ComputeJobDesc desc) {
        return text(compute_job_desc_error(desc, images));
    };
    const ComputeJobStorageOutput target{.image = out, .mip = 2};

    // An array input of a flat image and a cube input of a cube (a cube may also be an array).
    CHECK(error({.sampled_array = {.image = flat}, .storage = target}).empty());
    CHECK(
        error({.sampled_array = {.image = cube, .base_mip = 1, .mip_count = 5}, .storage = target})
            .empty());
    CHECK(error({.sampled_cube = {.image = cube, .base_mip = 0, .mip_count = 6}, .storage = target})
              .empty());

    // A cube slot needs a cube; an unknown image and a mip range off the end are refused.
    CHECK(!error({.sampled_cube = {.image = flat}, .storage = target}).empty());
    CHECK(!error({.sampled_array = {.image = ImageHandle{.id = 99}}, .storage = target}).empty());
    CHECK(
        !error({.sampled_cube = {.image = cube, .base_mip = 5, .mip_count = 2}, .storage = target})
             .empty());
    CHECK(!error({.sampled_cube = {.image = cube, .mip_count = 0}, .storage = target}).empty());
}

TEST_CASE("A job cannot read and write the same mip level", "[rhi][compute_job]") {
    Images images;
    const ImageHandle chain = images.add(
        {.cube = true, .usage = kStorageUsage, .mip_levels = 6, .array_layers = kCubeFaceCount});
    const auto error = [&](ComputeJobDesc desc) {
        return text(compute_job_desc_error(desc, images));
    };

    // One downsample step: read level 2, write level 3 of the same image.
    CHECK(error({.sampled_cube = {.image = chain, .base_mip = 2, .mip_count = 1},
                 .storage = {.image = chain, .mip = 3}})
              .empty());
    // The reverse order of levels is just as fine; only a shared level is a hazard.
    CHECK(error({.sampled_cube = {.image = chain, .base_mip = 4, .mip_count = 2},
                 .storage = {.image = chain, .mip = 3}})
              .empty());
    CHECK(!error({.sampled_cube = {.image = chain, .base_mip = 3, .mip_count = 1},
                  .storage = {.image = chain, .mip = 3}})
               .empty());
    // The storage level inside a longer sampled run (the whole chain) conflicts as well.
    CHECK(!error({.sampled_cube = {.image = chain, .base_mip = 0, .mip_count = 6},
                  .storage = {.image = chain, .mip = 3}})
               .empty());
    CHECK(!error({.sampled_array = {.image = chain, .base_mip = 2, .mip_count = 2},
                  .storage = {.image = chain, .mip = 3}})
               .empty());
}

TEST_CASE("The compute sampled state differs from the fragment one only by its stage",
          "[rhi][compute_job]") {
    const StateTranslation fragment = translate_state(ResourceState::ShaderReadOnly);
    const StateTranslation compute = translate_state(ResourceState::ComputeShaderReadOnly);
    CHECK(compute.layout == fragment.layout);
    CHECK(compute.access == fragment.access);
    CHECK(compute.stage == VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT);
    CHECK(fragment.stage == VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT);
}

TEST_CASE("A range barrier names exactly the requested subresources", "[rhi][compute_job]") {
    // Level 2 just written by a dispatch becomes the next dispatch's sampled input.
    const VkImageMemoryBarrier2 barrier = make_image_barrier(
        VK_NULL_HANDLE, ResourceState::ComputeWrite, ResourceState::ComputeShaderReadOnly,
        VK_IMAGE_ASPECT_COLOR_BIT, 2, 1, 1, 4);
    CHECK(barrier.subresourceRange.aspectMask == VK_IMAGE_ASPECT_COLOR_BIT);
    CHECK(barrier.subresourceRange.baseMipLevel == 2);
    CHECK(barrier.subresourceRange.levelCount == 1);
    CHECK(barrier.subresourceRange.baseArrayLayer == 1);
    CHECK(barrier.subresourceRange.layerCount == 4);
    CHECK(barrier.oldLayout == VK_IMAGE_LAYOUT_GENERAL);
    CHECK(barrier.newLayout == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    // The write must be visible to the next dispatch's read.
    CHECK(barrier.srcStageMask == VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT);
    CHECK(barrier.srcAccessMask == VK_ACCESS_2_SHADER_WRITE_BIT);
    CHECK(barrier.dstStageMask == VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT);
    CHECK(barrier.dstAccessMask == VK_ACCESS_2_SHADER_READ_BIT);

    // A fresh level written for the first time starts from an undefined layout.
    const VkImageMemoryBarrier2 first_write =
        make_image_barrier(VK_NULL_HANDLE, ResourceState::Undefined, ResourceState::ComputeWrite,
                           VK_IMAGE_ASPECT_COLOR_BIT, 0, 6, 0, 6);
    CHECK(first_write.oldLayout == VK_IMAGE_LAYOUT_UNDEFINED);
    CHECK(first_write.newLayout == VK_IMAGE_LAYOUT_GENERAL);
    CHECK(first_write.subresourceRange.levelCount == 6);
    CHECK(first_write.subresourceRange.layerCount == 6);

    // Handing the finished image to the fragment shader (the resting state of a built image).
    const VkImageMemoryBarrier2 release =
        make_image_barrier(VK_NULL_HANDLE, ResourceState::ComputeWrite,
                           ResourceState::ShaderReadOnly, VK_IMAGE_ASPECT_COLOR_BIT, 0, 6, 0, 6);
    CHECK(release.dstStageMask == VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT);
    CHECK(release.newLayout == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
}

TEST_CASE("The stricter fake enforces the compute job contract", "[rhi][compute_job]") {
    aurore::test::CountingDevice device;
    const ImageHandle chain = device.create_sampled_image({.width = 16,
                                                           .height = 16,
                                                           .mip_levels = 3,
                                                           .array_layers = kCubeFaceCount,
                                                           .cube = true,
                                                           .usage = kStorageUsage},
                                                          {});
    const PipelineHandle compute = device.create_compute_pipeline({});
    const PipelineHandle graphics = device.create_graphics_pipeline({});
    int calls = 0;
    const auto count = [&](CommandList&) { ++calls; };

    // A refused job never calls back and changes nothing.
    CHECK_FALSE(device.run_compute_job({}, count));
    CHECK_FALSE(device.run_compute_job({.storage = {.image = chain, .mip = 3}}, count));
    CHECK_FALSE(device.run_compute_job({.storage = {.image = chain}}, {}));
    CHECK(calls == 0);
    CHECK(device.compute_jobs_run() == 0);
    CHECK(device.rejected_compute_jobs() == 3);

    // A valid job sees exactly the transitions and dispatches it records.
    CHECK(device.run_compute_job({.storage = {.image = chain, .mip = 1}}, [&](CommandList& cmd) {
        cmd.transition_image(chain, {1, 1, 0, kCubeFaceCount}, ResourceState::Undefined,
                             ResourceState::ComputeWrite);
        cmd.bind_pipeline(compute);
        cmd.dispatch(1, 1, kCubeFaceCount);
    }));
    REQUIRE(device.last_job_transitions().size() == 1);
    CHECK(device.last_job_transitions()[0].range.base_mip == 1);
    CHECK(device.last_job_transitions()[0].after == ResourceState::ComputeWrite);
    CHECK(device.last_job_dispatches() == 1);

    // A range off the image, a graphics command or pipeline and a nested job are all errors, and an
    // exception leaves the device usable for the next job.
    const auto run_throwing = [&](const std::function<void(CommandList&)>& body) {
        return device.run_compute_job({.storage = {.image = chain}}, body);
    };
    CHECK_THROWS_AS(run_throwing([&](CommandList& cmd) {
                        cmd.transition_image(chain, {2, 2, 0, 1}, ResourceState::Undefined,
                                             ResourceState::ComputeWrite);
                    }),
                    std::invalid_argument);
    CHECK_THROWS_AS(run_throwing([&](CommandList& cmd) { cmd.draw(3); }), std::logic_error);
    CHECK_THROWS_AS(run_throwing([&](CommandList& cmd) { cmd.bind_pipeline(graphics); }),
                    std::logic_error);
    bool nested = true;
    CHECK(run_throwing([&](CommandList&) {
        nested = device.run_compute_job({.storage = {.image = chain}}, count);
    }));
    CHECK_FALSE(nested);
    CHECK(run_throwing(count));
    CHECK(calls == 1);

    device.destroy_image(chain);
    CHECK(device.invalid_destroys() == 0);
    CHECK_FALSE(device.run_compute_job({.storage = {.image = chain}}, count));
}
