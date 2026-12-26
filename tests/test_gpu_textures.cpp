// Textures, cube and 3D images and the bindless table on a real GPU. Hidden (gpu_bench.hpp); run it
// with `aurore_gpu_tests "[gpu]"`.

#include <aurore/rhi/device.hpp>

#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <random>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>

#include "gpu_bench.hpp"

using namespace aurore;
using rhi::ResourceState;
using test::Bytes;
using test::Rgba;

namespace {

constexpr rhi::ImageUsage kStorage = rhi::ImageUsage::Sampled | rhi::ImageUsage::Storage;

std::uint32_t word(const Rgba& texel) {
    std::uint32_t value = 0;
    std::memcpy(&value, texel.data(), sizeof(value));
    return value;
}

// The floats that GpuBench::texels reads from an image made of `halves`.
std::vector<float> floats(std::span<const std::uint16_t> halves) {
    std::vector<float> values;
    values.reserve(halves.size());
    for (const std::uint16_t half : halves) {
        values.push_back(test::half_to_float(half));
    }
    return values;
}

} // namespace

TEST_CASE("uploaded textures hold their pixels and their mip chain", "[.][gpu][rhi]") {
    const test::GpuLog log;
    {
        test::GpuBench bench;
        rhi::Device& device = bench.device();
        std::mt19937 random(7); // NOLINT(bugprone-random-generator-seed): reproducible
        // Several are pending at once; the third is more than a backend stages at once.
        constexpr std::array<std::array<std::uint32_t, 2>, 5> kExtents{
            {{100, 100}, {601, 100}, {4096, 2100}, {1, 7}, {100, 3}}};
        std::vector<rhi::Texture> textures;
        std::vector<std::vector<std::uint32_t>> expected; // the level count, then level 0
        for (const auto& [width, height] : kExtents) {
            const rhi::TextureDesc desc{.width = width,
                                        .height = height,
                                        .format = rhi::Format::R8G8B8A8_UNORM,
                                        .generate_mips = true};
            const Bytes pixels = test::random_bytes(random, std::size_t{width} * height * 4);
            textures.push_back(device.create_texture(desc, pixels));
            REQUIRE(textures.back().valid());
            std::vector<std::uint32_t>& words = expected.emplace_back(1 + pixels.size() / 4);
            words[0] = rhi::texture_mip_levels(desc);
            std::memcpy(words.data() + 1, pixels.data(), pixels.size());
        }
        for (std::size_t i = 0; i < textures.size(); ++i) {
            CAPTURE(i);
            const rhi::BufferHandle texels =
                bench.texels(textures[i], kExtents.at(i)[0], kExtents.at(i)[1], 1);
            CHECK(bench.difference(texels, expected[i]) == "none");
            device.destroy_buffer(texels);
            device.destroy_texture(textures[i]);
        }

        // Blocks of 8 x 8 texels in one colour stay exact for three levels.
        constexpr std::uint32_t kEdge = 32;
        constexpr std::uint32_t kLevels = 4;
        const rhi::TextureDesc desc{.width = kEdge,
                                    .height = kEdge,
                                    .format = rhi::Format::R8G8B8A8_UNORM,
                                    .generate_mips = true};
        std::vector<std::uint32_t> words{rhi::texture_mip_levels(desc)};
        for (std::uint32_t level = 0; level < kLevels; ++level) {
            const std::uint32_t block = 8U >> level;
            for (std::uint32_t y = 0; y < (kEdge >> level); ++y) {
                for (std::uint32_t x = 0; x < (kEdge >> level); ++x) {
                    words.push_back(word({static_cast<std::uint8_t>(x / block * 60),
                                          static_cast<std::uint8_t>(y / block * 70), 9, 200}));
                }
            }
        }
        const rhi::Texture blocks = device.create_texture(
            desc, std::as_bytes(std::span(words).subspan(1, std::size_t{kEdge} * kEdge)));
        REQUIRE(blocks.valid());
        const rhi::BufferHandle texels = bench.texels(blocks, kEdge, kEdge, kLevels);
        CHECK(bench.difference(texels, words) == "none");
        device.destroy_buffer(texels);
        device.destroy_texture(blocks);
    }
    log.check_clean();
}

TEST_CASE("a texture uploaded in parts equals one uploaded at once", "[.][gpu][rhi]") {
    const test::GpuLog log;
    {
        test::GpuBench bench;
        rhi::Device& device = bench.device();
        std::mt19937 random(9); // NOLINT(bugprone-random-generator-seed): reproducible
        const rhi::TextureDesc desc{.width = 100,
                                    .height = 90,
                                    .format = rhi::Format::R8G8B8A8_UNORM,
                                    .generate_mips = true};
        const std::size_t row = std::size_t{desc.width} * 4;
        const Bytes pixels = test::random_bytes(random, row * desc.height);
        const rhi::Texture whole = device.create_texture(desc, pixels);
        const rhi::Texture parts = device.begin_texture(desc);
        const rhi::Texture unfinished = device.begin_texture(desc);
        REQUIRE(whole.valid());
        REQUIRE(parts.valid());
        REQUIRE(unfinished.valid());
        const auto upload = [&](rhi::Texture texture, std::uint32_t first, std::size_t rows) {
            device.upload_texture_rows(texture, first,
                                       std::span(pixels).subspan(first * row, rows * row));
        };
        const auto frame = [&] { REQUIRE(device.render_frame([](rhi::CommandList&) {})); };
        upload(parts, 0, 1);
        upload(unfinished, 0, 10);
        frame();
        upload(parts, 1, 60);
        CHECK_THROWS_AS(upload(parts, 60, 1), std::invalid_argument); // out of order
        CHECK_THROWS_AS(device.upload_texture_rows(parts, 61, std::span(pixels).first(row + 1)),
                        std::invalid_argument);
        frame();
        upload(parts, 61, 29);
        CHECK_THROWS_AS(upload(parts, 0, 1), std::invalid_argument); // complete

        const std::uint32_t levels = rhi::texture_mip_levels(desc);
        std::size_t bytes = 4; // the level count
        for (std::uint32_t level = 0; level < levels; ++level) {
            bytes += std::size_t{rhi::sampled_image_mip_extent(desc.width, level)} *
                     rhi::sampled_image_mip_extent(desc.height, level) * 4;
        }
        const rhi::BufferHandle expected = bench.texels(whole, desc.width, desc.height, levels);
        const rhi::BufferHandle actual = bench.texels(parts, desc.width, desc.height, levels);
        CHECK(bench.difference(actual, expected, bytes) == "none");
        device.destroy_buffer(actual);
        device.destroy_buffer(expected);
        // Destroyed halfway, as an asset nobody waits for any more.
        device.destroy_texture(unfinished);
        device.destroy_texture(parts);
        device.destroy_texture(whole);
    }
    log.check_clean();
}

TEST_CASE("cube and 3D images hold their texels on every level, face and slice", "[.][gpu][rhi]") {
    const test::GpuLog log;
    {
        test::GpuBench bench;
        rhi::Device& device = bench.device();
        std::mt19937 random(11); // NOLINT(bugprone-random-generator-seed): reproducible
        const rhi::SampledImageDesc cube{.width = 16,
                                         .height = 16,
                                         .mip_levels = 3,
                                         .array_layers = rhi::kCubeFaceCount,
                                         .cube = true};
        const rhi::SampledImageDesc volume{.width = 17, .height = 9, .depth = 5};
        for (const rhi::SampledImageDesc& desc : {cube, volume}) {
            CAPTURE(desc.depth);
            std::vector<std::uint16_t> halves(rhi::sampled_image_data_bytes(desc) / 2);
            for (std::uint16_t& half : halves) {
                // Positive, normal and finite: a GPU may flush the others.
                half = static_cast<std::uint16_t>(0x0400 + random() % 0x7800);
            }
            const rhi::ImageHandle image =
                device.create_sampled_image(desc, std::as_bytes(std::span(halves)));
            REQUIRE(image.valid());
            const rhi::BufferHandle texels = bench.texels(image, desc);
            CHECK(bench.difference(texels, floats(halves)) == "none");
            device.destroy_buffer(texels);
            device.destroy_image(image);
        }
    }
    log.check_clean();
}

TEST_CASE("a direction samples the face and texel of a cube it points at", "[.][gpu][rhi]") {
    const test::GpuLog log;
    {
        test::GpuBench bench;
        rhi::Device& device = bench.device();
        // 2 x 2 texels per face, each with its own whole number.
        const rhi::SampledImageDesc desc{
            .width = 2, .height = 2, .array_layers = rhi::kCubeFaceCount, .cube = true};
        constexpr std::size_t kTexels = 24;
        std::vector<std::uint16_t> halves;
        std::vector<std::uint32_t> expected;
        for (std::uint16_t i = 0; i < kTexels; ++i) {
            // 32 + i as a half float.
            halves.insert(halves.end(), 4, static_cast<std::uint16_t>(0x5000 + (i << 5)));
            expected.push_back(32U + i);
        }
        REQUIRE(test::half_to_float(halves.back()) == 55.0F);
        const rhi::ImageHandle image =
            device.create_sampled_image(desc, std::as_bytes(std::span(halves)));
        REQUIRE(image.valid());
        // The faces are +x, -x, +y, -y, +z, -z, each seen from inside with its rows top-down.
        const rhi::PipelineHandle pipeline = bench.compute_pipeline(R"(
struct PassResources {
    TextureCube<float4> image;
    SamplerState linear_clamp;
    RWStructuredBuffer<uint> texels;
};
ParameterBlock<PassResources> pass;
static const float3 forward[6] = { float3(1, 0, 0), float3(-1, 0, 0), float3(0, 1, 0),
                                   float3(0, -1, 0), float3(0, 0, 1), float3(0, 0, -1) };
static const float3 right[6] = { float3(0, 0, -1), float3(0, 0, 1), float3(1, 0, 0),
                                 float3(1, 0, 0), float3(1, 0, 0), float3(-1, 0, 0) };
static const float3 down[6] = { float3(0, -1, 0), float3(0, -1, 0), float3(0, 0, 1),
                                float3(0, 0, -1), float3(0, -1, 0), float3(0, -1, 0) };
[shader("compute")][numthreads(24, 1, 1)] void main(uint3 id : SV_DispatchThreadID) {
    const uint face = id.x / 4;
    const float2 centre = float2(float(id.x % 2), float(id.x / 2 % 2)) - 0.5;
    const float3 direction = forward[face] + centre.x * right[face] + centre.y * down[face];
    pass.texels[id.x] =
        uint(round(pass.image.SampleLevel(pass.linear_clamp, direction * 3.0, 0.0).x));
}
)");
        const rhi::BufferHandle texels = bench.buffer(kTexels * 4);
        REQUIRE(device.run_compute_job([&](rhi::CommandList& cmd) {
            cmd.bind_pipeline(pipeline);
            cmd.bind_group(pipeline, "pass",
                           {{"image", rhi::SampledTextureView{.image = image}},
                            {"linear_clamp", rhi::StaticSampler::LinearClamp},
                            {"texels", rhi::BufferRange{.buffer = texels}}});
            cmd.dispatch(1, 1, 1);
        }));
        CHECK(bench.difference(texels, expected) == "none");
        device.destroy_buffer(texels);
        device.destroy_image(image);
        device.destroy_pipeline(pipeline);
    }
    log.check_clean();
}

TEST_CASE("a 3D image takes storage writes and filters between its slices", "[.][gpu][rhi]") {
    const test::GpuLog log;
    {
        test::GpuBench bench;
        rhi::Device& device = bench.device();
        const rhi::SampledImageDesc desc{.width = 6, .height = 5, .usage = kStorage, .depth = 4};
        const std::size_t count = std::size_t{desc.width} * desc.height * desc.depth;
        const rhi::ImageHandle image = device.create_sampled_image(desc, {});
        REQUIRE(image.valid());
        const rhi::PipelineHandle write = bench.compute_pipeline(R"(
struct PassResources { [format("rgba16f")] RWTexture3D<float4> image; };
ParameterBlock<PassResources> pass;
[shader("compute")][numthreads(6, 5, 4)] void main(uint3 id : SV_DispatchThreadID) {
    pass.image[id] = float4(float(id.x), float(id.y), float(id.z), float(id.x + 8 * id.z));
}
)");
        // Between two slices, or on the last one: the sampler clamps.
        const rhi::PipelineHandle sample = bench.compute_pipeline(R"(
struct PassResources {
    Texture3D<float4> image;
    SamplerState linear_clamp;
    RWStructuredBuffer<uint> texels;
};
ParameterBlock<PassResources> pass;
[shader("compute")][numthreads(6, 5, 4)] void main(uint3 id : SV_DispatchThreadID) {
    const float3 uvw = (float3(id) + float3(0.5, 0.5, 1.0)) / float3(6.0, 5.0, 4.0);
    const float4 texel = pass.image.SampleLevel(pass.linear_clamp, uvw, 0.0);
    pass.texels[(id.z * 5 + id.y) * 6 + id.x] =
        uint(round(texel.x * 2.0)) + (uint(round(texel.y * 2.0)) << 8) +
        (uint(round(texel.z * 2.0)) << 16);
}
)");
        const rhi::BufferHandle samples = bench.buffer(count * 4);
        REQUIRE(device.run_compute_job([&](rhi::CommandList& cmd) {
            cmd.transition_image(image, ResourceState::Undefined, ResourceState::ComputeWrite);
            cmd.bind_pipeline(write);
            cmd.bind_group(write, "pass", {{"image", rhi::StorageTextureView{.image = image}}});
            cmd.dispatch(1, 1, 1);
            cmd.transition_image(image, ResourceState::ComputeWrite,
                                 ResourceState::ComputeShaderReadOnly);
            cmd.bind_pipeline(sample);
            cmd.bind_group(sample, "pass",
                           {{"image", rhi::SampledTextureView{.image = image}},
                            {"linear_clamp", rhi::StaticSampler::LinearClamp},
                            {"texels", rhi::BufferRange{.buffer = samples}}});
            cmd.dispatch(1, 1, 1);
            cmd.transition_image(image, ResourceState::ComputeShaderReadOnly,
                                 ResourceState::ShaderReadOnly);
        }));
        std::vector<float> written;
        std::vector<std::uint32_t> sampled;
        for (std::uint32_t z = 0; z < desc.depth; ++z) {
            for (std::uint32_t y = 0; y < desc.height; ++y) {
                for (std::uint32_t x = 0; x < desc.width; ++x) {
                    for (const std::uint32_t value : {x, y, z, x + 8 * z}) {
                        written.push_back(static_cast<float>(value));
                    }
                    const std::uint32_t twice_z = z + 1 < desc.depth ? 2 * z + 1 : 2 * z;
                    sampled.push_back(2 * x + (2 * y << 8U) + (twice_z << 16U));
                }
            }
        }
        const rhi::BufferHandle texels = bench.texels(image, desc);
        CHECK(bench.difference(texels, written) == "none");
        CHECK(bench.difference(samples, sampled) == "none");
        for (const rhi::BufferHandle buffer : {texels, samples}) {
            device.destroy_buffer(buffer);
        }
        device.destroy_image(image);
        device.destroy_pipeline(write);
        device.destroy_pipeline(sample);
    }
    log.check_clean();
}

TEST_CASE("an 8-bit 3D image is written, uploaded and repeated across its border",
          "[.][gpu][rhi]") {
    const test::GpuLog log;
    {
        test::GpuBench bench;
        rhi::Device& device = bench.device();
        const rhi::SampledImageDesc desc{.width = 6,
                                         .height = 5,
                                         .format = rhi::Format::R8G8B8A8_UNORM,
                                         .usage = kStorage,
                                         .depth = 4};
        std::vector<std::uint32_t> written;
        std::vector<std::uint32_t> sampled;
        // Halfway to the next texel. After the last one comes the first.
        const auto middle = [](std::uint32_t i, std::uint32_t size) {
            return i + 1 < size ? 10 * i + 5 : 5 * i;
        };
        for (std::uint32_t z = 0; z < desc.depth; ++z) {
            for (std::uint32_t y = 0; y < desc.height; ++y) {
                for (std::uint32_t x = 0; x < desc.width; ++x) {
                    written.push_back(10 * x + (10 * y << 8U) + (10 * z << 16U) + (255U << 24U));
                    sampled.push_back(middle(x, desc.width) + (middle(y, desc.height) << 8U) +
                                      (middle(z, desc.depth) << 16U) + (255U << 24U));
                }
            }
        }
        const rhi::ImageHandle image = device.create_sampled_image(desc, {});
        const rhi::ImageHandle uploaded =
            device.create_sampled_image(desc, std::as_bytes(std::span(written)));
        REQUIRE(image.valid());
        REQUIRE(uploaded.valid());
        const rhi::PipelineHandle write = bench.compute_pipeline(R"(
struct PassResources { [format("rgba8")] RWTexture3D<float4> image; };
ParameterBlock<PassResources> pass;
[shader("compute")][numthreads(6, 5, 4)] void main(uint3 id : SV_DispatchThreadID) {
    pass.image[id] = float4(float3(id) * 10.0 / 255.0, 1.0);
}
)");
        // The texels, then the points between them, some turns of the image away.
        const rhi::PipelineHandle read = bench.compute_pipeline(R"(
struct PassResources {
    Texture3D<float4> image;
    SamplerState linear_repeat;
    RWStructuredBuffer<uint> texels;
};
ParameterBlock<PassResources> pass;
uint packed(float4 texel) {
    const uint4 bytes = uint4(round(texel * 255.0));
    return bytes.x + (bytes.y << 8) + (bytes.z << 16) + (bytes.w << 24);
}
[shader("compute")][numthreads(6, 5, 4)] void main(uint3 id : SV_DispatchThreadID) {
    const uint index = (id.z * 5 + id.y) * 6 + id.x;
    const float3 uvw = float3(id + 1) / float3(6.0, 5.0, 4.0) + float3(1.0, -2.0, 3.0);
    pass.texels[index] = packed(pass.image.Load(int4(id, 0)));
    pass.texels[120 + index] = packed(pass.image.SampleLevel(pass.linear_repeat, uvw, 0.0));
}
)");
        std::vector<std::uint32_t> expected = written;
        expected.insert(expected.end(), sampled.begin(), sampled.end());
        for (const rhi::ImageHandle source : {image, uploaded}) {
            CAPTURE(source == uploaded);
            const rhi::BufferHandle texels = bench.buffer(expected.size() * 4);
            REQUIRE(device.run_compute_job([&](rhi::CommandList& cmd) {
                if (source == image) {
                    cmd.transition_image(image, ResourceState::Undefined,
                                         ResourceState::ComputeWrite);
                    cmd.bind_pipeline(write);
                    cmd.bind_group(write, "pass",
                                   {{"image", rhi::StorageTextureView{.image = image}}});
                    cmd.dispatch(1, 1, 1);
                    cmd.transition_image(image, ResourceState::ComputeWrite,
                                         ResourceState::ComputeShaderReadOnly);
                }
                cmd.bind_pipeline(read);
                cmd.bind_group(read, "pass",
                               {{"image", rhi::SampledTextureView{.image = source}},
                                {"linear_repeat", rhi::StaticSampler::LinearRepeat},
                                {"texels", rhi::BufferRange{.buffer = texels}}});
                cmd.dispatch(1, 1, 1);
                if (source == image) {
                    cmd.transition_image(image, ResourceState::ComputeShaderReadOnly,
                                         ResourceState::ShaderReadOnly);
                }
            }));
            CHECK(bench.difference(texels, expected) == "none");
            device.destroy_buffer(texels);
        }
        device.destroy_image(image);
        device.destroy_image(uploaded);
        device.destroy_pipeline(write);
        device.destroy_pipeline(read);
    }
    log.check_clean();
}

TEST_CASE("one draw reads many slots of the bindless table", "[.][gpu][rhi]") {
    const test::GpuLog log;
    {
        test::GpuBench bench;
        rhi::Device& device = bench.device();
        constexpr std::uint32_t kSize = 16;
        constexpr std::size_t kColumns = 4;
        // The colours a target stores: the linear texture goes through its encoding, the sRGB one
        // comes back as it was. The top row of a texture is its first. No pixel shows its right
        // column.
        const auto create = [&](rhi::Format format, const Rgba& top, const Rgba& bottom) {
            constexpr Rgba kUnseen{10, 200, 90, 255};
            const std::array<std::uint32_t, 4> pixels{word(top), word(kUnseen), word(bottom),
                                                      word(kUnseen)};
            const rhi::Texture texture = device.create_texture(
                {.width = 2, .height = 2, .format = format}, std::as_bytes(std::span(pixels)));
            REQUIRE(texture.valid());
            return texture;
        };
        constexpr Rgba kGrey{90, 120, 200, 255};
        constexpr Rgba kRed{255, 0, 0, 255};
        constexpr Rgba kGreen{0, 255, 0, 255};
        constexpr Rgba kWhite{255, 255, 255, 255};
        constexpr auto kSrgb = rhi::Format::R8G8B8A8_SRGB;
        constexpr auto kLinear = rhi::Format::R8G8B8A8_UNORM;
        const std::uint32_t free_slots = device.free_texture_slots();
        std::array<rhi::Texture, kColumns> textures{
            create(kSrgb, kGrey, kRed), create(kLinear, kGrey, kGreen),
            create(kLinear, kRed, kWhite), create(kSrgb, kGreen, kGrey)};
        CHECK(device.free_texture_slots() == free_slots - kColumns);

        const auto vertex =
            bench.compile_file(rhi::ShaderStage::Vertex, "environment_background.vert.slang");
        const auto fragment = bench.compile(rhi::ShaderStage::Fragment, R"(
#include "bindless.slang"
struct PassResources { StructuredBuffer<uint> slots; };
ParameterBlock<PassResources> pass;
[shader("fragment")] float4 main(float4 position : SV_Position) : SV_Target {
    const uint2 pixel = uint2(position.xy);
    const uint slot = pass.slots[pixel.x / 4];
    // The centre of a texel, one whole texture away: the sampler repeats.
    const float2 uv = float2(1.25, (float(pixel.y / 4 % 2) + 0.5) / 2.0 - 3.0);
    const float4 sampled = sample_texture(slot, uv);
    const float4 graded = sample_texture_grad(slot, uv, float2(0.0), float2(0.0));
    if (any(texture_size(slot) != float2(2.0, 2.0))) {
        return float4(0.0, 0.0, 0.0, 0.0);
    }
    return pixel.y < 8 ? sampled : graded;
}
)");
        rhi::GraphicsPipelineDesc desc{};
        desc.vertex_shader = vertex.module_desc();
        desc.fragment_shader = fragment.module_desc();
        desc.color_attachment_format = kSrgb;
        const rhi::PipelineHandle pipeline = device.create_graphics_pipeline(desc);
        const rhi::BufferHandle slots = bench.buffer(kColumns * 4);
        const rhi::ImageHandle target = bench.target(kSize);
        const auto draw = [&] {
            std::array<std::uint32_t, kColumns> indices{};
            for (std::size_t i = 0; i < kColumns; ++i) {
                indices.at(i) = textures.at(i).bindless_index;
            }
            device.upload_buffer_data(slots, 0, indices.data(), sizeof(indices));
            return bench.draw_into({.color_image = target}, [&](rhi::CommandList& cmd) {
                cmd.bind_pipeline(pipeline);
                cmd.bind_group(pipeline, "pass", {{"slots", rhi::BufferRange{.buffer = slots}}});
                cmd.draw(3);
            });
        };
        const auto encoded = [](const Rgba& linear) {
            return test::srgb({static_cast<float>(linear[0]) / 255.0F,
                               static_cast<float>(linear[1]) / 255.0F,
                               static_cast<float>(linear[2]) / 255.0F, 1.0F});
        };
        std::array<std::array<Rgba, 2>, kColumns> expected{
            {{kGrey, kRed}, {encoded(kGrey), kGreen}, {kRed, kWhite}, {kGreen, kGrey}}};
        const auto wrong = [&] {
            return bench.mismatches(target, kSize, [&](std::uint32_t x, std::uint32_t y) {
                return expected.at(x / 4).at(y / 4 % 2);
            });
        };
        REQUIRE(draw());
        CHECK(wrong() == "none");

        // The slot of a destroyed texture serves the next one, and the others keep theirs.
        const std::uint32_t freed = textures[1].bindless_index;
        device.destroy_texture(textures[1]);
        device.wait_idle();
        CHECK(device.free_texture_slots() == free_slots - kColumns + 1);
        textures[1] = create(kSrgb, kWhite, kGrey);
        CHECK(textures[1].bindless_index == freed);
        expected[1] = {kWhite, kGrey};
        REQUIRE(draw());
        CHECK(wrong() == "none");

        for (const rhi::Texture& texture : textures) {
            device.destroy_texture(texture);
        }
        device.destroy_image(target);
        device.destroy_buffer(slots);
        device.destroy_pipeline(pipeline);
    }
    log.check_clean();
}
