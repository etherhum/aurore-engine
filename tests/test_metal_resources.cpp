// The resources of the Metal backend, read back with native copies, and when they are freed.
// Hidden: they need a GPU with Metal 4 (KI-0001).

#include <aurore/rhi/device.hpp>

#include <algorithm>
#include <array>
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_exception.hpp>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <functional>
#include <limits>
#include <optional>
#include <random>
#include <span>
#include <stdexcept>
#include <utility>
#include <vector>

#include "log_capture.hpp"
#include "metal_device.hpp"
#include "metal_validation.hpp"

using namespace aurore;
using Bytes = std::vector<std::byte>;

namespace {

constexpr std::size_t kMiB = std::size_t{1024} * 1024;
constexpr auto kRgba8 = rhi::Format::R8G8B8A8_UNORM;
constexpr rhi::BufferUsage kStorage =
    rhi::BufferUsage::StorageBuffer | rhi::BufferUsage::TransferDst;

Bytes random_bytes(std::mt19937& random, std::size_t size) {
    Bytes bytes(size);
    std::ranges::generate(bytes, [&] { return static_cast<std::byte>(random()); });
    return bytes;
}

// A device without a window, whose log must be clean at the end.
class Bench {
public:
    ~Bench() {
        device_.reset(); // submits what is pending
        CHECK(validation_.count("[error]") == 0);
        CHECK(log_.count("validation=true") == 1);
    }
    Bench() = default;
    Bench(const Bench&) = delete;
    Bench& operator=(const Bench&) = delete;
    Bench(Bench&&) = delete;
    Bench& operator=(Bench&&) = delete;

    [[nodiscard]] rhi::MetalDevice& device() {
        return *device_;
    }
    [[nodiscard]] std::size_t logged(const std::string& text) const {
        return log_.count(text);
    }
    [[nodiscard]] std::size_t resident() {
        device_->residency().commit();
        return device_->residency().set().allocationCount();
    }

    // The bytes that `copy` writes to a buffer, after the pending uploads.
    [[nodiscard]] Bytes
    copied(std::size_t size,
           const std::function<void(MTL4::ComputeCommandEncoder&, const MTL::Buffer*)>& copy) {
        const rhi::AutoreleasePool pool;
        const auto staging =
            rhi::own(device_->handle().newBuffer(size, MTL::ResourceStorageModeShared), "buffer");
        device_->residency().add(staging.get());
        device_->run([&](MTL4::CommandBuffer& commands) {
            MTL4::ComputeCommandEncoder& encoder = *commands.computeCommandEncoder();
            encoder.barrierAfterQueueStages(MTL::StageAll, MTL::StageBlit,
                                            MTL4::VisibilityOptionDevice);
            copy(encoder, staging.get());
            encoder.endEncoding();
        });
        device_->residency().remove(staging.get());
        Bytes bytes(size);
        std::memcpy(bytes.data(), staging->contents(), size);
        return bytes;
    }
    [[nodiscard]] Bytes read(rhi::BufferHandle buffer) {
        const rhi::MetalBuffer& source = *device_->resources().find(buffer);
        return copied(source.desc.size, [&](auto& encoder, const MTL::Buffer* to) {
            encoder.copyFromBuffer(source.buffer.get(), 0, to, 0, source.desc.size);
        });
    }
    // Every level of an image, then every layer of a level, tightly packed.
    [[nodiscard]] Bytes read(rhi::ImageHandle image, std::size_t texel_bytes) {
        const rhi::MetalImage& source = *device_->resources().find(image);
        struct Part {
            std::uint32_t level;
            std::uint32_t layer;
            MTL::Size size;
            std::size_t offset;
        };
        std::vector<Part> parts;
        std::size_t total = 0;
        for (std::uint32_t level = 0; level < source.mip_levels; ++level) {
            const MTL::Size size(rhi::sampled_image_mip_extent(source.desc.width, level),
                                 rhi::sampled_image_mip_extent(source.desc.height, level),
                                 rhi::sampled_image_mip_extent(source.depth, level));
            for (std::uint32_t layer = 0; layer < source.desc.array_layers; ++layer) {
                parts.push_back({level, layer, size, total});
                total += size.width * size.height * size.depth * texel_bytes;
            }
        }
        return copied(total, [&](auto& encoder, const MTL::Buffer* to) {
            for (const Part& part : parts) {
                encoder.copyFromTexture(source.texture.get(), part.layer, part.level,
                                        MTL::Origin(0, 0, 0), part.size, to, part.offset,
                                        part.size.width * texel_bytes,
                                        part.size.width * part.size.height * texel_bytes);
            }
        });
    }

private:
    test::LogCapture validation_{rhi::kValidationLogCategory};
    test::LogCapture log_{"RHI"};
    std::optional<rhi::MetalDevice> device_{
        std::in_place, rhi::DeviceDesc{.window = {}, .enable_validation = true}};
};

bool starts_with(const Bytes& actual, const Bytes& expected) {
    return actual.size() >= expected.size() &&
           std::equal(expected.begin(), expected.end(), actual.begin());
}

} // namespace

TEST_CASE("Metal buffers hold their uploads in call order", "[.][gpu][rhi]") {
    Bench bench;
    rhi::MetalDevice& device = bench.device();
    std::mt19937 random(5); // NOLINT(bugprone-random-generator-seed): reproducible
    // More than the staging blocks hold together.
    constexpr std::size_t kSize = 40 * kMiB;
    const Bytes source = random_bytes(random, kSize);
    Bytes expected = random_bytes(random, kSize);
    const rhi::BufferHandle buffer = device.create_buffer({.size = kSize, .usage = kStorage});
    // The first upload is a plain write: nothing is submitted for it.
    const std::uint64_t before = device.queue().submitted();
    device.upload_buffer_data(buffer, 0, expected.data(), kSize);
    device.wait_idle();
    CHECK(device.queue().submitted() == before);
    CHECK((bench.read(buffer) == expected));
    // From now on the GPU may be reading it, so an upload is a copy on its timeline.
    const std::uint64_t used = device.queue().submitted();
    device.upload_buffer_data(buffer, 0, expected.data(), 64);
    device.wait_idle();
    CHECK(device.queue().submitted() == used + 1);

    for (int round = 0; round < 3; ++round) {
        for (int i = 0; i < 150; ++i) {
            // Some above a staging block, which get a buffer of their own.
            const std::size_t largest = i % 15 == 0 ? 12 * kMiB : 30000;
            const std::size_t size = 1 + random() % largest;
            const std::size_t to = random() % (kSize - size);
            const std::size_t from = random() % (kSize - size);
            device.upload_buffer_data(buffer, to, source.data() + from, size);
            std::memcpy(expected.data() + to, source.data() + from, size);
        }
        REQUIRE((bench.read(buffer) == expected));
    }
    // Each kind of buffer takes uploads.
    for (const rhi::MemoryUsage memory :
         {rhi::MemoryUsage::CpuToGpu, rhi::MemoryUsage::GpuToCpu, rhi::MemoryUsage::GpuOnly}) {
        const rhi::BufferHandle other =
            device.create_buffer({.size = 4096, .usage = kStorage, .memory = memory});
        const Bytes first = random_bytes(random, 4096);
        const Bytes second = random_bytes(random, 4096);
        device.upload_buffer_data(other, 0, first.data(), first.size());
        CHECK((bench.read(other) == first));
        device.upload_buffer_data(other, 0, second.data(), second.size());
        CHECK((bench.read(other) == second));
        device.destroy_buffer(other);
    }
    device.destroy_buffer(buffer);
}

TEST_CASE("Metal textures hold their pixels and their mip chain", "[.][gpu][rhi]") {
    Bench bench;
    rhi::MetalDevice& device = bench.device();
    std::mt19937 random(7); // NOLINT(bugprone-random-generator-seed): reproducible
    // Several are pending at once; the third is more than the staging blocks hold.
    constexpr std::array<std::array<std::uint32_t, 2>, 5> kExtents{
        {{100, 100}, {601, 100}, {4096, 2100}, {1, 7}, {100, 3}}};
    std::vector<rhi::Texture> textures;
    std::vector<Bytes> expected;
    for (const auto& [width, height] : kExtents) {
        expected.push_back(random_bytes(random, std::size_t{width} * height * 4));
        textures.push_back(device.create_texture(
            {.width = width, .height = height, .format = kRgba8, .generate_mips = true},
            expected.back()));
        REQUIRE(textures.back().valid());
    }
    for (std::size_t i = 0; i < textures.size(); ++i) {
        CAPTURE(i);
        CHECK(starts_with(bench.read(textures[i].image, 4), expected[i]));
        device.destroy_texture(textures[i]);
    }

    // Blocks of 8 x 8 texels in one colour stay exact for three more levels, in both formats.
    for (const rhi::Format format : {kRgba8, rhi::Format::R8G8B8A8_SRGB}) {
        std::vector<std::uint32_t> words;
        for (std::uint32_t level = 0; level < 4; ++level) {
            for (std::uint32_t y = 0; y < (32U >> level); ++y) {
                for (std::uint32_t x = 0; x < (32U >> level); ++x) {
                    const std::uint32_t block = 8U >> level;
                    words.push_back(0xC8000000U | ((x / block) * 60) | ((y / block) * 70 << 8U));
                }
            }
        }
        const std::span<const std::byte> bytes = std::as_bytes(std::span(words));
        const rhi::Texture blocks = device.create_texture(
            {.width = 32, .height = 32, .format = format, .generate_mips = true},
            bytes.first(std::size_t{32} * 32 * 4));
        CHECK(starts_with(bench.read(blocks.image, 4), Bytes(bytes.begin(), bytes.end())));
        device.destroy_texture(blocks);
    }

    // In parts, with submissions between them: every level equals the whole texture's.
    const rhi::TextureDesc desc{
        .width = 100, .height = 90, .format = kRgba8, .generate_mips = true};
    constexpr std::size_t kRow = 400;
    const Bytes pixels = random_bytes(random, kRow * desc.height);
    const rhi::Texture whole = device.create_texture(desc, pixels);
    const rhi::Texture parts = device.begin_texture(desc);
    const auto upload = [&](std::uint32_t first, std::size_t rows) {
        device.upload_texture_rows(parts, first,
                                   std::span(pixels).subspan(first * kRow, rows * kRow));
    };
    upload(0, 1);
    device.wait_idle();
    upload(1, 60);
    CHECK_THROWS_AS(upload(60, 1), std::invalid_argument);
    CHECK_THROWS_AS(device.upload_texture_rows(parts, 61, std::span(pixels).first(kRow + 1)),
                    std::invalid_argument);
    CHECK_THROWS_AS(device.upload_texture_rows(parts, 61, {}), std::invalid_argument);
    CHECK_THROWS_AS(device.upload_texture_rows(parts, 61, std::span(pixels).first(kRow * 30)),
                    std::invalid_argument);
    upload(61, 29);
    CHECK_THROWS_AS(upload(0, 1), std::invalid_argument);
    CHECK((bench.read(parts.image, 4) == bench.read(whole.image, 4)));
    device.destroy_texture(parts);
    device.destroy_texture(whole);
    CHECK_THROWS_AS(upload(0, 1), std::invalid_argument);
}

TEST_CASE("Metal sampled images hold every level, layer and slice", "[.][gpu][rhi]") {
    Bench bench;
    rhi::MetalDevice& device = bench.device();
    std::mt19937 random(11); // NOLINT(bugprone-random-generator-seed): reproducible
    const std::array<rhi::SampledImageDesc, 6> descs{
        {{.width = 16, .height = 16, .mip_levels = 5, .array_layers = 6, .cube = true},
         {.width = 17, .height = 9, .depth = 5},
         {.width = 33, .height = 20, .mip_levels = 6, .array_layers = 3},
         {.width = 5, .height = 7, .mip_levels = 3},
         {.width = 1200, .height = 1100}, // above a staging block
         {.width = 17, .height = 9, .format = rhi::Format::R8G8B8A8_UNORM, .depth = 5}}};
    constexpr std::array kTypes{MTL::TextureTypeCube, MTL::TextureType3D, MTL::TextureType2DArray,
                                MTL::TextureType2D,   MTL::TextureType2D, MTL::TextureType3D};
    for (std::size_t i = 0; i < descs.size(); ++i) {
        CAPTURE(i);
        const Bytes data = random_bytes(random, rhi::sampled_image_data_bytes(descs.at(i)));
        const rhi::ImageHandle image = device.create_sampled_image(descs.at(i), data);
        REQUIRE(image.valid());
        CHECK(device.resources().find(image)->texture->textureType() == kTypes.at(i));
        CHECK((bench.read(image, rhi::sampled_image_texel_bytes(descs.at(i).format)) == data));
        device.destroy_image(image);
    }
    // Without data, for a compute pass to write.
    const rhi::ImageHandle empty =
        device.create_sampled_image({.width = 8,
                                     .height = 8,
                                     .usage = rhi::ImageUsage::Sampled | rhi::ImageUsage::Storage,
                                     .depth = 8},
                                    {});
    REQUIRE(empty.valid());
    CHECK((device.resources().find(empty)->texture->usage() & MTL::TextureUsageShaderWrite) != 0);
    CHECK_FALSE(device.create_sampled_image({.width = 4, .height = 4}, Bytes(7)).valid());
    CHECK(bench.logged("create_sampled_image: data size must be 0") == 1);
}

TEST_CASE("Metal textures take a slot until the GPU has finished with them", "[.][gpu][rhi]") {
    Bench bench;
    rhi::MetalDevice& device = bench.device();
    constexpr rhi::TextureDesc kDesc{.width = 1, .height = 1};
    const std::uint32_t capacity = device.free_texture_slots();
    CHECK(capacity == rhi::kMetalBindlessTextures);
    const std::size_t resident = bench.resident();

    const Bytes pixel(4);
    const rhi::Texture first = device.create_texture(kDesc, pixel);
    const rhi::Texture second = device.create_texture(kDesc, pixel);
    CHECK(device.free_texture_slots() == capacity - 2);
    device.destroy_texture(first);
    device.destroy_texture(first); // the handle is dead already
    CHECK(device.resources().find(first.image) == nullptr);
    CHECK(device.free_texture_slots() == capacity - 2);
    // An upload batch is no reason to free it: a frame being recorded may still name it.
    device.upload_texture_rows(device.begin_texture(kDesc), 0, pixel);
    const Bytes large(rhi::MetalUploads::kBlockBytes + 1);
    const rhi::BufferHandle buffer =
        device.create_buffer({.size = large.size(), .usage = kStorage});
    const std::uint64_t submitted = device.queue().submitted();
    device.run([](MTL4::CommandBuffer&) {});
    CHECK(device.queue().submitted() == submitted + 2);
    const rhi::Texture third = device.create_texture(kDesc, pixel);
    device.destroy_texture(third);
    device.upload_buffer_data(buffer, 0, large.data(), large.size());
    device.upload_buffer_data(buffer, 0, large.data(), large.size()); // submits the first
    CHECK(device.queue().submitted() == submitted + 3);
    device.queue().wait(submitted + 3);
    device.resources().collect(device.queue().completed());
    CHECK(device.resources().textures().members().at(third.bindless_index) == third.image);
    CHECK(device.resources().textures().members().at(first.bindless_index) != first.image);
    device.wait_idle();
    CHECK_FALSE(device.resources().textures().members().at(third.bindless_index).valid());
    CHECK(device.free_texture_slots() == capacity - 2);
    // The freed slot serves the next texture.
    CHECK(device.create_texture(kDesc, pixel).bindless_index == third.bindless_index);
    device.destroy_buffer(buffer);
    device.wait_idle();
    // Three textures and one staging block are left, not the buffers of the large uploads.
    CHECK(bench.resident() == resident + 4);

    while (device.free_texture_slots() > 0) {
        REQUIRE(device.begin_texture(kDesc).valid());
    }
    CHECK_FALSE(device.begin_texture(kDesc).valid());
    CHECK(bench.logged("all 16384 bindless texture slots are in use") == 1);
    device.destroy_texture(second);
    device.wait_idle();
    const rhi::Texture last = device.create_texture(kDesc, pixel);
    CHECK(last.bindless_index == second.bindless_index);

    // Freed once the GPU has passed the submission that ends its use, not before. That submission
    // is made up below, so its upload must be over.
    device.wait_idle();
    device.destroy_texture(last);
    const std::uint64_t value = device.queue().submitted() + 5;
    device.resources().submitted(value);
    device.resources().collect(value - 1);
    CHECK(device.free_texture_slots() == 0);
    device.resources().collect(value);
    CHECK(device.free_texture_slots() == 1);

    CHECK_FALSE(device.create_texture({.width = 2, .height = 1}, pixel).valid());
    CHECK(bench.logged("create_texture: pixel span size must equal") == 1);
    CHECK_FALSE(device.begin_texture({.width = 0, .height = 1}).valid());
    CHECK(bench.logged("begin_texture: extent must not be zero") == 1);
}

TEST_CASE("the Metal table and views of a texture last until the GPU has finished",
          "[.][gpu][rhi]") {
    Bench bench;
    rhi::MetalDevice& device = bench.device();
    constexpr rhi::TextureDesc kDesc{.width = 4, .height = 4, .generate_mips = true};
    const rhi::Texture texture = device.create_texture(kDesc, Bytes(64));
    const rhi::MetalBindlessTable& table = device.resources().textures();
    const std::uint32_t slot = texture.bindless_index;
    const MTL::Texture& whole = *device.resources().find(texture.image)->texture.get();
    CHECK(table.texture(slot)._impl == whole.gpuResourceID()._impl);
    CHECK(table.texture(slot + 1)._impl == 0);

    // The image itself where the shape and the levels are its own, else one view per part.
    using enum rhi::TextureShape;
    CHECK(&device.resources().view(texture.image, Texture2D, 0, 3) == &whole);
    const auto view = NS::RetainPtr(
        const_cast<MTL::Texture*>(&device.resources().view(texture.image, Texture2D, 1, 1)));
    CHECK(view->width() == 2);
    CHECK(view->mipmapLevelCount() == 1);
    CHECK(&device.resources().view(texture.image, Texture2D, 1, 1) == view.get());
    const MTL::Texture& array = device.resources().view(texture.image, Texture2DArray, 1, 1);
    CHECK(array.textureType() == MTL::TextureType2DArray);
    CHECK(&device.resources().view(texture.image, Texture2D, 1, 2) != view.get());
    CHECK(device.resources().find(texture.image)->views.size() == 3);

    device.wait_idle();
    const std::size_t resident = bench.resident();
    const NS::UInteger owners = view->retainCount();
    device.destroy_texture(texture);
    const std::uint64_t value = device.queue().submitted() + 5; // made up: the GPU is not there yet
    device.resources().submitted(value);
    device.resources().collect(value - 1);
    CHECK(table.texture(slot)._impl != 0);
    CHECK(view->retainCount() == owners);
    CHECK(bench.resident() == resident);
    device.resources().collect(value);
    CHECK(table.texture(slot)._impl == 0);
    CHECK(view->retainCount() == owners - 1);
    CHECK(bench.resident() == resident - 1);
}

TEST_CASE("a Metal texture comes from an image file", "[.][gpu][rhi]") {
    Bench bench;
    rhi::MetalDevice& device = bench.device();
    const std::filesystem::path folder = AURORE_ASSETS_DIR "/textures";
    const rhi::Texture white = device.create_texture_from_file(folder / "white_1x1.png");
    REQUIRE(white.valid());
    CHECK(device.resources().find(white.image)->desc.format == rhi::Format::R8G8B8A8_SRGB);
    CHECK((bench.read(white.image, 4) == Bytes(4, std::byte{0xFF})));
    CHECK_FALSE(device.create_texture_from_file(folder / "missing.png").valid());
    CHECK(bench.logged("Failed to load texture") == 1);
}

TEST_CASE("placed Metal resources share their memory", "[.][gpu][rhi]") {
    Bench bench;
    rhi::MetalDevice& device = bench.device();
    constexpr rhi::ImageDesc kImage{.width = 64,
                                    .height = 64,
                                    .format = rhi::Format::R8G8B8A8_SRGB,
                                    .usage = rhi::ImageUsage::ColorAttachment |
                                             rhi::ImageUsage::Sampled |
                                             rhi::ImageUsage::TransferSrc};
    constexpr rhi::BufferDesc kBuffer{.size = 16384, .usage = kStorage};
    const rhi::MemoryRequirements image_needs = device.memory_requirements(kImage);
    const rhi::MemoryRequirements buffer_needs = device.memory_requirements(kBuffer);
    CHECK(image_needs.size >= 16384);
    CHECK(buffer_needs.size >= kBuffer.size);
    CHECK(image_needs.size % image_needs.alignment == 0);
    CHECK(image_needs.memory_types == buffer_needs.memory_types);

    const std::uint64_t alignment = std::max(image_needs.alignment, buffer_needs.alignment);
    const std::uint64_t second =
        (std::max(image_needs.size, buffer_needs.size) + alignment - 1) / alignment * alignment;
    const std::size_t resident = bench.resident();
    const rhi::MemoryHandle memory =
        device.create_memory({.size = second + buffer_needs.size,
                              .alignment = alignment,
                              .memory_types = image_needs.memory_types});
    const rhi::ImageHandle image = device.create_placed_image(kImage, memory, 0);
    const rhi::BufferHandle aliased = device.create_placed_buffer(kBuffer, memory, 0);
    const rhi::BufferHandle beside = device.create_placed_buffer(kBuffer, memory, second);
    CHECK(bench.resident() == resident + 1); // the heap alone

    // A placed buffer never takes a plain write: the GPU may still use its memory.
    std::mt19937 random(13); // NOLINT(bugprone-random-generator-seed): reproducible
    const Bytes data = random_bytes(random, kBuffer.size);
    device.upload_buffer_data(beside, 0, data.data(), data.size());
    device.upload_buffer_data(aliased, 0, data.data(), data.size());
    CHECK((bench.read(aliased) == data));
    device.run([&](MTL4::CommandBuffer& commands) {
        const auto pass = rhi::make_descriptor<MTL4::RenderPassDescriptor>();
        MTL::RenderPassColorAttachmentDescriptor& color = *pass->colorAttachments()->object(0);
        color.setTexture(device.resources().find(image)->texture.get());
        color.setLoadAction(MTL::LoadActionClear);
        color.setStoreAction(MTL::StoreActionStore);
        color.setClearColor(MTL::ClearColor(1.0, 0.0, 1.0, 1.0));
        MTL4::RenderCommandEncoder& clear = *commands.renderCommandEncoder(pass.get());
        clear.barrierAfterQueueStages(MTL::StageAll, MTL::StageAll,
                                      MTL4::VisibilityOptionDevice |
                                          MTL4::VisibilityOptionResourceAlias);
        clear.endEncoding();
    });
    const auto pixels = device.read_image_rgba8_sync(image, 0, 0, 64, 64);
    REQUIRE(pixels.has_value());
    bool magenta = true;
    for (std::size_t i = 0; i < pixels->size(); ++i) {
        magenta = magenta && pixels->at(i) == (i % 4 == 1 ? 0 : 255);
    }
    CHECK(magenta);
    CHECK_FALSE((bench.read(aliased) == data));
    CHECK((bench.read(beside) == data));

    const auto refused = [](const char* message) { return Catch::Matchers::Message(message); };
    constexpr const char* kNoFit = "placed resource: it does not fit the memory";
    constexpr const char* kNotLive = "placed resource: the memory is not live";
    CHECK_THROWS_MATCHES(device.create_placed_buffer(kBuffer, memory, 1), std::invalid_argument,
                         refused(kNoFit));
    CHECK_THROWS_MATCHES(device.create_placed_buffer(kBuffer, memory, second + alignment),
                         std::invalid_argument, refused(kNoFit));
    CHECK_THROWS_MATCHES(device.create_placed_image(kImage, memory,
                                                    std::numeric_limits<std::uint64_t>::max() /
                                                        alignment * alignment),
                         std::invalid_argument, refused(kNoFit));
    CHECK_THROWS_MATCHES(device.create_placed_image(kImage, {}, 0), std::invalid_argument,
                         refused(kNotLive));
    CHECK_THROWS_AS(device.create_memory({}), std::invalid_argument);
    CHECK_THROWS_AS(device.memory_requirements(rhi::BufferDesc{}), std::invalid_argument);
    CHECK_THROWS_AS(device.memory_requirements(rhi::ImageDesc{}), std::invalid_argument);

    device.destroy_image(image);
    device.destroy_buffer(aliased);
    device.destroy_buffer(beside);
    device.destroy_memory(memory);
    CHECK_THROWS_MATCHES(device.create_placed_buffer(kBuffer, memory, 0), std::invalid_argument,
                         refused(kNotLive));
    device.wait_idle();
    CHECK(bench.resident() == resident + 1); // the staging block of the uploads
}

TEST_CASE("Metal readbacks return the texels they name", "[.][gpu][rhi]") {
    Bench bench;
    rhi::MetalDevice& device = bench.device();
    constexpr auto kUsage = rhi::ImageUsage::ColorAttachment | rhi::ImageUsage::TransferSrc;
    constexpr rhi::ImageDesc kIds{
        .width = 7, .height = 5, .format = rhi::Format::R32G32_UINT, .usage = kUsage};
    constexpr rhi::ImageDesc kColor{.width = 7,
                                    .height = 5,
                                    .format = rhi::Format::R8G8B8A8_SRGB,
                                    .usage = kUsage | rhi::ImageUsage::Sampled};
    const rhi::ImageHandle ids = device.create_image(kIds);
    const rhi::ImageHandle color = device.create_image(kColor);
    // Each texel holds its own coordinates.
    std::vector<std::array<std::uint32_t, 2>> words;
    std::vector<std::array<std::uint8_t, 4>> texels;
    for (std::uint32_t y = 0; y < 5; ++y) {
        for (std::uint32_t x = 0; x < 7; ++x) {
            words.push_back({x, 0xFFFFFF00U + y});
            texels.push_back({static_cast<std::uint8_t>(x), static_cast<std::uint8_t>(y), 3, 4});
        }
    }
    const rhi::BufferHandle source = device.create_buffer({.size = 1024, .usage = kStorage});
    device.upload_buffer_data(source, 0, words.data(), 35 * 8);
    device.upload_buffer_data(source, 512, texels.data(), 35 * 4);
    device.run([&](MTL4::CommandBuffer& commands) {
        MTL4::ComputeCommandEncoder& copy = *commands.computeCommandEncoder();
        const MTL::Buffer* const from = device.resources().find(source)->buffer.get();
        copy.copyFromBuffer(from, 0, 56, 0, MTL::Size(7, 5, 1),
                            device.resources().find(ids)->texture.get(), 0, 0,
                            MTL::Origin(0, 0, 0));
        copy.copyFromBuffer(from, 512, 28, 0, MTL::Size(7, 5, 1),
                            device.resources().find(color)->texture.get(), 0, 0,
                            MTL::Origin(0, 0, 0));
        copy.endEncoding();
    });
    CHECK(device.read_image_pixel_uint2_sync(ids, 0, 0) == words[0]);
    CHECK(device.read_image_pixel_uint2_sync(ids, 6, 3) == words[27]);
    CHECK(device.read_image_pixel_uint2_sync(ids, 6, 4) == words[34]);
    const auto region = device.read_image_rgba8_sync(color, 2, 1, 3, 2);
    REQUIRE(region.has_value());
    REQUIRE(region->size() == 24);
    CHECK(std::memcmp(region->data(), &texels[9], 12) == 0);
    CHECK(std::memcmp(region->data() + 12, &texels[16], 12) == 0);

    CHECK_FALSE(device.read_image_pixel_uint2_sync(ids, 7, 0).has_value());
    CHECK_FALSE(device.read_image_pixel_uint2_sync(ids, 0, 5).has_value());
    CHECK_FALSE(device.read_image_pixel_uint2_sync(color, 0, 0).has_value());
    CHECK_FALSE(device.read_image_pixel_uint2_sync({}, 0, 0).has_value());
    CHECK_FALSE(device.read_image_rgba8_sync(ids, 0, 0, 1, 1).has_value());
    CHECK_FALSE(device.read_image_rgba8_sync(color, 5, 0, 3, 1).has_value());
    CHECK_FALSE(device.read_image_rgba8_sync(color, 0, 0, 0, 1).has_value());
    for (const auto& [layers, usage] :
         {std::pair{2U, kUsage}, std::pair{1U, rhi::ImageUsage::ColorAttachment}}) {
        rhi::ImageDesc desc = kIds;
        desc.array_layers = layers;
        desc.usage = usage;
        const rhi::ImageHandle refused = device.create_image(desc);
        CHECK_FALSE(device.read_image_pixel_uint2_sync(refused, 0, 0).has_value());
        device.destroy_image(refused);
    }
    device.destroy_image(ids);
    CHECK_FALSE(device.read_image_pixel_uint2_sync(ids, 0, 0).has_value());
}

TEST_CASE("the memory of a Metal device returns after a thousand cycles", "[.][gpu][rhi]") {
    Bench bench;
    rhi::MetalDevice& device = bench.device();
    constexpr rhi::ImageDesc kTarget{.width = 64,
                                     .height = 64,
                                     .format = rhi::Format::D32_SFLOAT,
                                     .usage = rhi::ImageUsage::DepthStencilAttachment,
                                     .array_layers = 2};
    const Bytes pixels(std::size_t{128} * 128 * 4, std::byte{1});
    const auto cycle = [&](int i) {
        const rhi::Texture texture = device.create_texture(
            {.width = 128, .height = 128, .format = kRgba8, .generate_mips = true}, pixels);
        const rhi::Texture unfinished = device.begin_texture({.width = 128, .height = 128});
        device.upload_texture_rows(unfinished, 0, std::span(pixels).first(1024));
        const rhi::BufferHandle buffer = device.create_buffer({.size = 65536, .usage = kStorage});
        device.upload_buffer_data(buffer, 0, pixels.data(), pixels.size());
        const rhi::ImageHandle target = device.create_image(kTarget);
        const rhi::ImageHandle cube = device.create_sampled_image(
            {.width = 16, .height = 16, .array_layers = 6, .cube = true}, Bytes(12288));
        const rhi::MemoryHandle memory = device.create_memory(device.memory_requirements(kTarget));
        const rhi::ImageHandle placed = device.create_placed_image(kTarget, memory, 0);
        if (i % 3 == 0) {
            device.run([](MTL4::CommandBuffer&) {});
        }
        for (const rhi::ImageHandle image : {target, cube, placed}) {
            device.destroy_image(image);
        }
        device.destroy_memory(memory);
        device.destroy_buffer(buffer);
        device.destroy_texture(unfinished);
        device.destroy_texture(texture);
        if (i % 7 == 0) {
            device.wait_idle();
        }
    };
    // All staging blocks and command allocators exist after these.
    const Bytes large(rhi::MetalUploads::kBlockBytes);
    const rhi::BufferHandle buffer =
        device.create_buffer({.size = large.size(), .usage = kStorage});
    device.wait_idle();
    for (std::size_t i = 0; i < 2 * rhi::MetalUploads::kBlocks; ++i) {
        device.run([](MTL4::CommandBuffer&) {});
        device.upload_buffer_data(buffer, 0, large.data(), large.size());
    }
    device.destroy_buffer(buffer);
    for (int i = 0; i < 100; ++i) {
        cycle(i);
    }
    device.wait_idle();
    const std::uint64_t bytes = device.memory_budget().usage_bytes;
    const std::size_t resident = bench.resident();
    const std::uint32_t slots = device.free_texture_slots();
    for (int i = 0; i < 1000; ++i) {
        cycle(i);
    }
    device.wait_idle();
    // Shader validation has pools of its own, which may take one more step of 2 MiB. A leak of a
    // single 16 KiB page per cycle is four times what this allows.
    const std::uint64_t pools = rhi::shader_validation_requested() ? 4 * kMiB : 0;
    CHECK(device.memory_budget().usage_bytes <= bytes + pools);
    CHECK(bench.resident() == resident);
    CHECK(device.free_texture_slots() == slots);
}
