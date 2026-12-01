#include <aurore/rhi/descriptor.hpp>
#include <aurore/rhi/handles.hpp>
#include <aurore/rhi/types.hpp>

#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <string_view>

#include "../engine/rhi/vulkan/src/vulkan_descriptors.hpp"

using namespace aurore::rhi;

namespace {

SampledImageDesc cube_desc(std::uint32_t edge, std::uint32_t mips) {
    SampledImageDesc desc{};
    desc.width = edge;
    desc.height = edge;
    desc.mip_levels = mips;
    desc.array_layers = 6;
    desc.cube = true;
    return desc;
}

std::string_view error_of(const SampledImageDesc& desc, std::size_t data_bytes = 0) {
    const char* error = sampled_image_desc_error(desc, data_bytes);
    return error != nullptr ? std::string_view{error} : std::string_view{};
}

} // namespace

TEST_CASE("Sampled image mip extents never reach zero", "[rhi][sampled_image]") {
    CHECK(sampled_image_mip_extent(1024, 0) == 1024);
    CHECK(sampled_image_mip_extent(1024, 3) == 128);
    CHECK(sampled_image_mip_extent(5, 1) == 2);
    CHECK(sampled_image_mip_extent(8, 3) == 1);
    CHECK(sampled_image_mip_extent(8, 4) == 1);
    CHECK(sampled_image_mip_extent(8, 40) == 1);
}

TEST_CASE("A full mip chain ends at one texel", "[rhi][sampled_image]") {
    CHECK(sampled_image_full_chain(1, 1) == 1);
    CHECK(sampled_image_full_chain(256, 256) == 9);
    CHECK(sampled_image_full_chain(1024, 512) == 11);
    CHECK(sampled_image_full_chain(8192, 1) == 14);
    // The chain follows the larger edge: a 4 x 4 image has 3 levels (4, 2, 1).
    CHECK(sampled_image_full_chain(4, 4) == 3);
}

TEST_CASE("Sampled image data is mip-major then layer-major at 8 bytes per texel",
          "[rhi][sampled_image]") {
    // The 1 x 1 cube and the 1 x 1 lookup of the device placeholders.
    CHECK(sampled_image_data_bytes(cube_desc(1, 1)) == 6 * 8);
    SampledImageDesc single{.width = 1, .height = 1};
    CHECK(sampled_image_data_bytes(single) == 8);

    SampledImageDesc flat{.width = 4, .height = 4};
    CHECK(sampled_image_data_bytes(flat) == 4 * 4 * 8);

    // 4 x 2 with three levels: (4 x 2) + (2 x 1) + (1 x 1) texels.
    SampledImageDesc rectangle{.width = 4, .height = 2, .mip_levels = 3};
    CHECK(sampled_image_data_bytes(rectangle) == (8 + 2 + 1) * 8);

    // 4 x 4 cube, three levels, six faces each.
    CHECK(sampled_image_data_bytes(cube_desc(4, 3)) == (16 + 4 + 1) * 6 * 8);

    // A 2D array counts every layer of every level.
    SampledImageDesc array{.width = 2, .height = 2, .mip_levels = 2, .array_layers = 3};
    CHECK(sampled_image_data_bytes(array) == (4 + 1) * 3 * 8);
}

TEST_CASE("Valid sampled image descriptions are accepted with or without data",
          "[rhi][sampled_image]") {
    SampledImageDesc lookup{.width = 128, .height = 128};
    CHECK(error_of(lookup).empty());
    CHECK(error_of(lookup, sampled_image_data_bytes(lookup)).empty());

    // The environment cube of ADR-0023: 256 x 256 faces and a six-level chain, written later by
    // the GPU (Storage, no initial data) or uploaded whole.
    SampledImageDesc environment = cube_desc(256, 6);
    environment.usage = ImageUsage::Sampled | ImageUsage::Storage;
    CHECK(error_of(environment).empty());
    environment.usage = ImageUsage::Sampled | ImageUsage::TransferDst | ImageUsage::TransferSrc;
    CHECK(error_of(environment, sampled_image_data_bytes(environment)).empty());

    // The largest extent and the full chain of an equirectangular source.
    SampledImageDesc source{.width = kMaxTextureExtent, .height = kMaxTextureExtent / 2};
    source.mip_levels = sampled_image_full_chain(source.width, source.height);
    CHECK(error_of(source).empty());

    SampledImageDesc array{.width = 8, .height = 8, .mip_levels = 4, .array_layers = 4};
    CHECK(error_of(array, sampled_image_data_bytes(array)).empty());
}

TEST_CASE("Invalid sampled image descriptions are refused with a specific cause",
          "[rhi][sampled_image]") {
    SampledImageDesc desc{.width = 16, .height = 16};

    SampledImageDesc wrong_format = desc;
    wrong_format.format = Format::R8G8B8A8_SRGB;
    CHECK(error_of(wrong_format) == "format must be R16G16B16A16_SFLOAT");

    SampledImageDesc zero_width = desc;
    zero_width.width = 0;
    CHECK(error_of(zero_width) == "extent must not be zero");
    SampledImageDesc zero_height = desc;
    zero_height.height = 0;
    CHECK(error_of(zero_height) == "extent must not be zero");

    SampledImageDesc too_wide = desc;
    too_wide.width = kMaxTextureExtent + 1;
    CHECK(error_of(too_wide) == "extent exceeds kMaxTextureExtent");
    SampledImageDesc too_tall = desc;
    too_tall.height = kMaxTextureExtent + 1;
    CHECK(error_of(too_tall) == "extent exceeds kMaxTextureExtent");

    SampledImageDesc no_layers = desc;
    no_layers.array_layers = 0;
    CHECK(error_of(no_layers) == "array_layers must be in [1, kMaxSampledImageLayers]");
    SampledImageDesc too_many_layers = desc;
    too_many_layers.array_layers = kMaxSampledImageLayers + 1;
    CHECK(error_of(too_many_layers) == "array_layers must be in [1, kMaxSampledImageLayers]");

    SampledImageDesc five_faces = cube_desc(16, 1);
    five_faces.array_layers = 5;
    CHECK(error_of(five_faces) == "a cube image needs exactly 6 array layers");
    SampledImageDesc cube_array = cube_desc(16, 1);
    cube_array.array_layers = 12;
    CHECK(error_of(cube_array) == "a cube image needs exactly 6 array layers");
    SampledImageDesc rectangular_cube = cube_desc(16, 1);
    rectangular_cube.height = 8;
    CHECK(error_of(rectangular_cube) == "a cube image must be square");

    SampledImageDesc no_mips = desc;
    no_mips.mip_levels = 0;
    CHECK(error_of(no_mips) == "mip_levels must be in [1, the full chain of the extent]");
    SampledImageDesc beyond_chain = desc;
    beyond_chain.mip_levels = sampled_image_full_chain(16, 16) + 1;
    CHECK(error_of(beyond_chain) == "mip_levels must be in [1, the full chain of the extent]");

    SampledImageDesc not_sampled = desc;
    not_sampled.usage = ImageUsage::Storage;
    CHECK(error_of(not_sampled) == "usage must contain Sampled");
    SampledImageDesc attachment = desc;
    attachment.usage = ImageUsage::Sampled | ImageUsage::ColorAttachment;
    CHECK(error_of(attachment) ==
          "usage may only add Storage, TransferSrc and TransferDst to Sampled");
    SampledImageDesc depth = desc;
    depth.usage = ImageUsage::Sampled | ImageUsage::DepthStencilAttachment;
    CHECK(error_of(depth) == "usage may only add Storage, TransferSrc and TransferDst to Sampled");
}

TEST_CASE("The layer cap is inclusive and a description error outranks a data error",
          "[rhi][sampled_image]") {
    SampledImageDesc array{.width = 2, .height = 2, .array_layers = kMaxSampledImageLayers};
    CHECK(error_of(array, sampled_image_data_bytes(array)).empty());

    // The first problem wins: the wrong format is reported even when the data size is also wrong.
    SampledImageDesc wrong_format{.width = 4, .height = 4, .format = Format::R8G8B8A8_SRGB};
    CHECK(error_of(wrong_format, 3) == "format must be R16G16B16A16_SFLOAT");
}

TEST_CASE("Initial data must be absent or exactly the whole image", "[rhi][sampled_image]") {
    const SampledImageDesc desc = cube_desc(4, 3);
    const std::size_t whole = sampled_image_data_bytes(desc);
    REQUIRE(whole == 1008);

    CHECK(error_of(desc, 0).empty());
    CHECK(error_of(desc, whole).empty());
    const std::string_view cause =
        "data size must be 0 or the mip-major, layer-major byte count of every level";
    CHECK(error_of(desc, whole - 1) == cause);
    CHECK(error_of(desc, whole + 1) == cause);
    // Only the first level, or one face of it: a partial upload is not a mip chain.
    CHECK(error_of(desc, 4 * 4 * 6 * 8) == cause);
    CHECK(error_of(desc, 4 * 4 * 8) == cause);
}

TEST_CASE("The environment binding state records the latest request and applies it once",
          "[rhi][environment]") {
    EnvironmentBindingState state;
    CHECK_FALSE(state.dirty());
    CHECK_FALSE(state.cube().valid());
    CHECK_FALSE(state.brdf_lookup().valid());

    const ImageHandle cube{.id = 7};
    const ImageHandle lookup{.id = 8};
    state.request(cube, lookup);
    CHECK(state.dirty());
    CHECK(state.cube() == cube);
    CHECK(state.brdf_lookup() == lookup);

    // The latest call before the frame wins.
    const ImageHandle other_cube{.id = 9};
    state.request(other_cube, lookup);
    CHECK(state.cube() == other_cube);
    CHECK(state.brdf_lookup() == lookup);

    state.mark_applied();
    CHECK_FALSE(state.dirty());
    CHECK(state.cube() == other_cube);

    // A request that repeats the applied pair does not dirty the state, so a caller that binds
    // every frame never makes the device drain the GPU.
    state.request(other_cube, lookup);
    CHECK_FALSE(state.dirty());

    // A changed pair, in either binding, always does.
    state.request(other_cube, ImageHandle{.id = 10});
    CHECK(state.dirty());
    state.mark_applied();
    state.request(cube, ImageHandle{.id = 10});
    CHECK(state.dirty());
}

TEST_CASE("A repeated request while a rewrite is pending stays pending", "[rhi][environment]") {
    EnvironmentBindingState state;
    const ImageHandle cube{.id = 4};
    state.request(cube, ImageHandle{});
    state.request(cube, ImageHandle{});
    CHECK(state.dirty());
    state.mark_applied();
    CHECK_FALSE(state.dirty());
}

TEST_CASE("The initial state already matches the placeholders", "[rhi][environment]") {
    EnvironmentBindingState state;
    // Requesting the placeholders at start-up changes nothing the device has to rewrite.
    state.request(ImageHandle{}, ImageHandle{});
    CHECK_FALSE(state.dirty());
}

TEST_CASE("A null request restores each placeholder", "[rhi][environment]") {
    EnvironmentBindingState state;
    state.request(ImageHandle{.id = 1}, ImageHandle{.id = 2});
    state.mark_applied();

    state.request(ImageHandle{}, ImageHandle{.id = 2});
    CHECK(state.dirty());
    CHECK_FALSE(state.cube().valid());
    CHECK(state.brdf_lookup().valid());

    state.mark_applied();
    state.request(ImageHandle{}, ImageHandle{});
    CHECK(state.dirty());
    CHECK_FALSE(state.cube().valid());
    CHECK_FALSE(state.brdf_lookup().valid());
}

TEST_CASE("Destroying a requested image falls back to its placeholder", "[rhi][environment]") {
    const ImageHandle cube{.id = 5};
    const ImageHandle lookup{.id = 6};
    EnvironmentBindingState state;
    state.request(cube, lookup);
    state.mark_applied();

    // An image that was never requested changes nothing.
    CHECK_FALSE(state.on_destroy(ImageHandle{.id = 99}));
    CHECK_FALSE(state.dirty());
    CHECK(state.cube() == cube);

    // The null handle is not an image.
    CHECK_FALSE(state.on_destroy(ImageHandle{}));
    CHECK_FALSE(state.dirty());

    // The requested cube: its binding falls back, the lookup stays, the descriptors rewrite.
    CHECK(state.on_destroy(cube));
    CHECK(state.dirty());
    CHECK_FALSE(state.cube().valid());
    CHECK(state.brdf_lookup() == lookup);

    // A second destroy of the same image is not a hit and does not dirty an applied state.
    state.mark_applied();
    CHECK_FALSE(state.on_destroy(cube));
    CHECK_FALSE(state.dirty());

    CHECK(state.on_destroy(lookup));
    CHECK(state.dirty());
    CHECK_FALSE(state.brdf_lookup().valid());
}

TEST_CASE("One image bound to both slots falls back in both when destroyed", "[rhi][environment]") {
    const ImageHandle image{.id = 11};
    EnvironmentBindingState state;
    state.request(image, image);
    state.mark_applied();
    CHECK(state.on_destroy(image));
    CHECK(state.dirty());
    CHECK_FALSE(state.cube().valid());
    CHECK_FALSE(state.brdf_lookup().valid());
}

TEST_CASE("Destroying a requested image before its request was applied still falls back",
          "[rhi][environment]") {
    EnvironmentBindingState state;
    const ImageHandle cube{.id = 3};
    state.request(cube, ImageHandle{});
    // Request and destroy in the same frame: the next frame start must bind the placeholder, never
    // the image that is about to be destroyed.
    CHECK(state.on_destroy(cube));
    CHECK(state.dirty());
    CHECK_FALSE(state.cube().valid());
}
