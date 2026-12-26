#include "gpu_bench.hpp"

#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>

#include "test_scratch.hpp"

namespace aurore::test {

namespace {

constexpr const char* kNone = "none";
constexpr std::uint32_t kGroup = 64;
// The most groups one dispatch may have in a dimension on every device.
constexpr std::uint32_t kMaxGroups = 65535;
constexpr std::uint32_t kReportPixels = 3;

// The mirror of digest().
constexpr const char* kCompareShader = R"(
struct PassResources {
    StructuredBuffer<uint> actual;
    StructuredBuffer<uint> expected;
    RWStructuredBuffer<uint> report; // different words, the first of them, the digest of `actual`
};
ParameterBlock<PassResources> pass;
struct Constants { uint first; uint count; uint reset; uint _pad0; };
[[vk::push_constant]] Constants pc;
uint mix_word(uint word, uint index) {
    uint hash = (word ^ (index * 0x9E3779B9u)) * 0x85EBCA6Bu;
    hash = (hash ^ (hash >> 13)) * 0xC2B2AE35u;
    return hash ^ (hash >> 16);
}
[shader("compute")][numthreads(64, 1, 1)] void main(uint3 id : SV_DispatchThreadID) {
    if (pc.reset != 0) {
        if (id.x == 0) {
            pass.report[0] = 0;
            pass.report[1] = 0xFFFFFFFFu;
            pass.report[2] = 0;
        }
        return;
    }
    if (id.x >= pc.count) {
        return;
    }
    const uint index = pc.first + id.x;
    const uint word = pass.actual[index];
    InterlockedAdd(pass.report[2], mix_word(word, index));
    if (word != pass.expected[index]) {
        InterlockedAdd(pass.report[0], 1);
        InterlockedMin(pass.report[1], index);
    }
}
)";

// Three pixels: the number of different words and the first of them, the digest and a constant that
// proves the draw ran, and the first pair of different words.
constexpr const char* kReportShader = R"(
struct PassResources {
    StructuredBuffer<uint> actual;
    StructuredBuffer<uint> expected;
    StructuredBuffer<uint> report;
};
ParameterBlock<PassResources> pass;
struct Output { float4 color : SV_Target0; uint2 words : SV_Target1; };
[shader("fragment")] Output main(float4 position : SV_Position) {
    Output output;
    output.color = float4(0.0, 0.0, 0.0, 1.0);
    const uint pixel = uint(position.x);
    const uint first = pass.report[1];
    output.words = uint2(pass.report[0], first);
    if (pixel == 1) {
        output.words = uint2(pass.report[2], 0x600DF00Du);
    } else if (pixel == 2) {
        output.words = first == 0xFFFFFFFFu ? uint2(0, 0)
                                            : uint2(pass.actual[first], pass.expected[first]);
    }
    return output;
}
)";
constexpr std::uint32_t kDrawn = 0x600DF00D;

constexpr const char* kTableTexelShader = R"(
#include "bindless.slang"
struct PassResources { RWStructuredBuffer<uint> texels; };
ParameterBlock<PassResources> pass;
struct Constants { uint slot; uint level; uint width; uint height; uint first; };
[[vk::push_constant]] Constants pc;
[shader("compute")][numthreads(8, 8, 1)] void main(uint3 id : SV_DispatchThreadID) {
    if (all(id == 0) && pc.level == 0) {
        uint width;
        uint height;
        uint levels;
        bindless.textures[pc.slot].GetDimensions(0, width, height, levels);
        pass.texels[0] = levels;
    }
    if (id.x < pc.width && id.y < pc.height) {
        const float4 texel = bindless.textures[pc.slot].Load(int3(id.xy, pc.level));
        const uint4 bytes = uint4(round(texel * 255.0));
        pass.texels[pc.first + id.y * pc.width + id.x] =
            bytes.x | (bytes.y << 8) | (bytes.z << 16) | (bytes.w << 24);
    }
}
)";

// `slice` is a layer or a depth slice.
constexpr const char* kLayerTexelShader = R"(
struct PassResources { Texture2DArray<float4> image; RWStructuredBuffer<uint4> texels; };
ParameterBlock<PassResources> pass;
struct Constants { uint width; uint height; uint slices; uint first; };
[[vk::push_constant]] Constants pc;
[shader("compute")][numthreads(8, 8, 1)] void main(uint3 id : SV_DispatchThreadID) {
    if (id.x < pc.width && id.y < pc.height && id.z < pc.slices) {
        pass.texels[pc.first + (id.z * pc.height + id.y) * pc.width + id.x] =
            asuint(pass.image.Load(int4(id, 0)));
    }
}
)";
constexpr const char* kVolumeTexelShader = R"(
struct PassResources { Texture3D<float4> image; RWStructuredBuffer<uint4> texels; };
ParameterBlock<PassResources> pass;
struct Constants { uint width; uint height; uint slices; uint first; };
[[vk::push_constant]] Constants pc;
[shader("compute")][numthreads(8, 8, 1)] void main(uint3 id : SV_DispatchThreadID) {
    if (id.x < pc.width && id.y < pc.height && id.z < pc.slices) {
        pass.texels[pc.first + (id.z * pc.height + id.y) * pc.width + id.x] =
            asuint(pass.image.Load(int4(id, 0)));
    }
}
)";

std::uint32_t groups(std::uint32_t extent) {
    return (extent + 7) / 8;
}

std::uint8_t unorm(float value) {
    return static_cast<std::uint8_t>(std::lround(std::clamp(value, 0.0F, 1.0F) * 255.0F));
}

const std::filesystem::path& scratch() {
    static const std::filesystem::path dir = [] {
        const std::filesystem::path path = process_scratch_root() / "gpu";
        std::filesystem::create_directories(path);
        std::filesystem::copy_file(std::filesystem::path(AURORE_SHADERS_DIR) / "bindless.slang",
                                   path / "bindless.slang");
        return path;
    }();
    return dir;
}

} // namespace

const char* const kColorVertexShader = R"(
struct VertexOutput {
    float4 position : SV_Position;
    float4 color : COLOR0;
};
[shader("vertex")] VertexOutput main(float3 position : POSITION, float4 color : COLOR0) {
    VertexOutput output;
    output.position = float4(position, 1.0);
    output.color = color;
    return output;
}
)";
const char* const kColorFragmentShader = R"(
[shader("fragment")] float4 main(float4 color : COLOR0) : SV_Target {
    return color;
}
)";

Bytes random_bytes(std::mt19937& random, std::size_t size) {
    Bytes bytes(size);
    for (std::size_t at = 0; at < size; at += sizeof(std::uint32_t)) {
        const auto word = static_cast<std::uint32_t>(random());
        std::memcpy(bytes.data() + at, &word, std::min(sizeof(word), size - at));
    }
    return bytes;
}

Rgba srgb(const std::array<float, 4>& linear) {
    const auto encode = [](float c) {
        return unorm(c <= 0.0031308F ? c * 12.92F : (1.055F * std::pow(c, 1.0F / 2.4F)) - 0.055F);
    };
    return {encode(linear[0]), encode(linear[1]), encode(linear[2]), unorm(linear[3])};
}

bool near(const Rgba& actual, const Rgba& expected) {
    for (std::size_t c = 0; c < actual.size(); ++c) {
        if (std::abs(int{actual.at(c)} - int{expected.at(c)}) > 1) {
            return false;
        }
    }
    return true;
}

float half_to_float(std::uint16_t half) {
    const int exponent = (half >> 10) & 0x1F;
    const int mantissa = half & 0x3FF;
    const float value = exponent == 0
                            ? std::ldexp(static_cast<float>(mantissa), -24)
                            : std::ldexp(static_cast<float>(mantissa + 1024), exponent - 25);
    return (half & 0x8000) != 0 ? -value : value;
}

std::uint32_t digest(std::span<const std::uint32_t> words) {
    std::uint32_t sum = 0;
    std::uint32_t index = 0;
    for (const std::uint32_t word : words) {
        std::uint32_t hash = (word ^ (index++ * 0x9E3779B9U)) * 0x85EBCA6BU;
        hash = (hash ^ (hash >> 13U)) * 0xC2B2AE35U;
        sum += hash ^ (hash >> 16U);
    }
    return sum;
}

void GpuLog::check_clean() const {
    CHECK(rhi_.count("validation=true") == 1);
    CHECK(validation_.count("[error]") == 0);
    CHECK(validation_.count("[warning]") == 0);
}

GpuBench::GpuBench()
    : window_(platform::Window::create({.width = 320, .height = 180, .hidden = true}, input_)),
      device_(rhi::Device::create({.window = window_->native_window(),
                                   .width = window_->pixel_size().width,
                                   .height = window_->pixel_size().height,
                                   .enable_validation = true})) {}

GpuBench::~GpuBench() {
    for (const auto& [source, pipeline] : pipelines_) {
        device_->destroy_pipeline(pipeline);
    }
    if (report_pipeline_.valid()) {
        device_->destroy_pipeline(report_pipeline_);
        device_->destroy_image(report_color_);
        device_->destroy_image(report_words_);
    }
}

shader_system::CompiledShader GpuBench::compile(rhi::ShaderStage stage, std::string_view source) {
    const std::filesystem::path path =
        scratch() / ("shader_" + std::to_string(shaders_++) + ".slang");
    std::ofstream(path, std::ios::binary) << source;
    return shader_system::compile({.source_path = path,
                                   .format = device_->capabilities().shader_format,
                                   .stage = stage,
                                   .entry_point = "main",
                                   .defines = {},
                                   .intermediate_dir = scratch()});
}

shader_system::CompiledShader GpuBench::compile_file(rhi::ShaderStage stage,
                                                     const std::string& name) {
    return shader_system::compile({.source_path = std::filesystem::path(AURORE_SHADERS_DIR) / name,
                                   .format = device_->capabilities().shader_format,
                                   .stage = stage,
                                   .entry_point = "main",
                                   .defines = {},
                                   .intermediate_dir = scratch()});
}

rhi::PipelineHandle GpuBench::compute_pipeline(std::string_view source,
                                               std::uint32_t push_constant_size) {
    const shader_system::CompiledShader shader = compile(rhi::ShaderStage::Compute, source);
    return device_->create_compute_pipeline(
        {.compute_shader = shader.module_desc(), .push_constant_size = push_constant_size});
}

rhi::PipelineHandle GpuBench::cached(const char* source, std::uint32_t push_constant_size) {
    const auto found = pipelines_.find(source);
    return found != pipelines_.end()
               ? found->second
               : pipelines_.emplace(source, compute_pipeline(source, push_constant_size))
                     .first->second;
}

rhi::PipelineHandle GpuBench::report_pipeline() {
    if (!report_pipeline_.valid()) {
        const auto vertex =
            compile_file(rhi::ShaderStage::Vertex, "environment_background.vert.slang");
        const auto fragment = compile(rhi::ShaderStage::Fragment, kReportShader);
        rhi::GraphicsPipelineDesc desc{};
        desc.vertex_shader = vertex.module_desc();
        desc.fragment_shader = fragment.module_desc();
        desc.color_attachment_format = rhi::Format::R8G8B8A8_SRGB;
        desc.auxiliary_color_attachment_format = rhi::Format::R32G32_UINT;
        report_pipeline_ = device_->create_graphics_pipeline(desc);
        const auto image = [&](rhi::Format format) {
            return device_->create_image(
                {.width = kReportPixels,
                 .height = 1,
                 .format = format,
                 .usage = rhi::ImageUsage::ColorAttachment | rhi::ImageUsage::TransferSrc});
        };
        report_color_ = image(rhi::Format::R8G8B8A8_SRGB);
        report_words_ = image(rhi::Format::R32G32_UINT);
    }
    return report_pipeline_;
}

rhi::BufferHandle GpuBench::buffer(std::size_t size, rhi::BufferUsage usage) {
    return device_->create_buffer(
        {.size = size,
         .usage = usage | rhi::BufferUsage::StorageBuffer | rhi::BufferUsage::TransferDst,
         .memory = rhi::MemoryUsage::GpuOnly});
}

rhi::BufferHandle GpuBench::buffer(std::span<const std::byte> data, rhi::BufferUsage usage) {
    const rhi::BufferHandle handle = buffer(data.size(), usage);
    device_->upload_buffer_data(handle, 0, data.data(), data.size());
    return handle;
}

std::string GpuBench::difference(rhi::BufferHandle actual, std::span<const std::byte> expected) {
    const rhi::BufferHandle reference = buffer(expected);
    const Comparison result = compare(actual, reference, expected.size());
    device_->destroy_buffer(reference);
    if (result.difference != kNone) {
        return result.difference;
    }
    std::vector<std::uint32_t> words(expected.size() / sizeof(std::uint32_t));
    std::memcpy(words.data(), expected.data(), expected.size());
    return result.digest == digest(words) ? kNone : "both buffers hold the same wrong words";
}

std::string GpuBench::difference(rhi::BufferHandle actual, rhi::BufferHandle expected,
                                 std::size_t size) {
    return compare(actual, expected, size).difference;
}

GpuBench::Comparison GpuBench::compare(rhi::BufferHandle actual, rhi::BufferHandle expected,
                                       std::size_t size) {
    REQUIRE(size != 0);
    REQUIRE(size % sizeof(std::uint32_t) == 0);
    const auto count = static_cast<std::uint32_t>(size / sizeof(std::uint32_t));
    const rhi::BufferHandle report = buffer(std::size_t{16});
    const rhi::PipelineHandle compute = cached(kCompareShader, 16);
    const rhi::PipelineHandle draw = report_pipeline();
    const std::array<rhi::BindGroupResource, 3> resources{
        {{.name = "actual", .value = rhi::BufferRange{.buffer = actual}},
         {.name = "expected", .value = rhi::BufferRange{.buffer = expected}},
         {.name = "report", .value = rhi::BufferRange{.buffer = report}}}};
    REQUIRE(device_->run_compute_job([&](rhi::CommandList& cmd) {
        cmd.bind_pipeline(compute);
        cmd.bind_group(compute, "pass", resources);
        const auto dispatch = [&](std::uint32_t first, std::uint32_t words, std::uint32_t reset) {
            const std::array<std::uint32_t, 4> constants{first, words, reset, 0};
            cmd.push_constants(compute, constants.data(), sizeof(constants));
            cmd.dispatch((words + kGroup - 1) / kGroup, 1, 1);
        };
        dispatch(0, 1, 1);
        cmd.memory_barrier(rhi::ResourceState::ComputeWrite, rhi::ResourceState::ComputeReadWrite);
        for (std::uint32_t first = 0; first < count; first += kMaxGroups * kGroup) {
            dispatch(first, std::min(count - first, kMaxGroups * kGroup), 0);
        }
    }));
    REQUIRE(device_->render_frame([&](rhi::CommandList& cmd) {
        for (const rhi::ImageHandle image : {report_color_, report_words_}) {
            cmd.transition_image(image, rhi::ResourceState::Undefined,
                                 rhi::ResourceState::ColorAttachmentWrite);
        }
        cmd.begin_offscreen_rendering(
            {.color_image = report_color_, .auxiliary_color_image = report_words_});
        cmd.bind_pipeline(draw);
        cmd.bind_group(draw, "pass", resources);
        cmd.draw(3);
        cmd.end_rendering();
    }));
    std::array<std::array<std::uint32_t, 2>, kReportPixels> pixels{};
    for (std::uint32_t x = 0; x < kReportPixels; ++x) {
        const auto read = device_->read_image_pixel_uint2_sync(report_words_, x, 0);
        REQUIRE(read.has_value());
        pixels.at(x) = read.value_or(std::array<std::uint32_t, 2>{});
    }
    device_->destroy_buffer(report);
    Comparison result{.difference = kNone, .digest = pixels[1][0]};
    if (pixels[1][1] != kDrawn) {
        result.difference = "the comparison was not drawn";
    } else if (pixels[0][0] != 0) {
        result.difference = std::to_string(pixels[0][0]) + " of " + std::to_string(count) +
                            " words differ, the first at " + std::to_string(pixels[0][1]) + ": " +
                            std::to_string(pixels[2][0]) + " instead of " +
                            std::to_string(pixels[2][1]);
    }
    return result;
}

rhi::BufferHandle GpuBench::texels(rhi::Texture texture, std::uint32_t width, std::uint32_t height,
                                   std::uint32_t levels) {
    std::uint32_t words = 1;
    for (std::uint32_t level = 0; level < levels; ++level) {
        words += rhi::sampled_image_mip_extent(width, level) *
                 rhi::sampled_image_mip_extent(height, level);
    }
    const rhi::BufferHandle result = buffer(std::size_t{words} * sizeof(std::uint32_t));
    const rhi::PipelineHandle pipeline = cached(kTableTexelShader, 20);
    REQUIRE(device_->run_compute_job([&](rhi::CommandList& cmd) {
        cmd.bind_pipeline(pipeline);
        cmd.bind_group(pipeline, "pass", {{"texels", rhi::BufferRange{.buffer = result}}});
        std::uint32_t first = 1;
        for (std::uint32_t level = 0; level < levels; ++level) {
            const std::uint32_t w = rhi::sampled_image_mip_extent(width, level);
            const std::uint32_t h = rhi::sampled_image_mip_extent(height, level);
            const std::array<std::uint32_t, 5> constants{texture.bindless_index, level, w, h,
                                                         first};
            cmd.push_constants(pipeline, constants.data(), sizeof(constants));
            cmd.dispatch(groups(w), groups(h), 1);
            first += w * h;
        }
    }));
    return result;
}

rhi::BufferHandle GpuBench::texels(rhi::ImageHandle image, const rhi::SampledImageDesc& desc) {
    // At least 1: a refused format has no texel size, and no image either.
    const std::size_t texel_bytes =
        std::max<std::size_t>(rhi::sampled_image_texel_bytes(desc.format), 1);
    const std::size_t count = rhi::sampled_image_data_bytes(desc) / texel_bytes;
    const rhi::BufferHandle result = buffer(count * 4 * sizeof(float));
    const rhi::PipelineHandle pipeline =
        cached(desc.depth > 1 ? kVolumeTexelShader : kLayerTexelShader, 16);
    REQUIRE(device_->run_compute_job([&](rhi::CommandList& cmd) {
        cmd.bind_pipeline(pipeline);
        std::uint32_t first = 0;
        for (std::uint32_t level = 0; level < desc.mip_levels; ++level) {
            const std::uint32_t w = rhi::sampled_image_mip_extent(desc.width, level);
            const std::uint32_t h = rhi::sampled_image_mip_extent(desc.height, level);
            const std::uint32_t slices = std::max(desc.depth, desc.array_layers);
            cmd.bind_group(pipeline, "pass",
                           {{"image", rhi::SampledTextureView{.image = image, .base_mip = level}},
                            {"texels", rhi::BufferRange{.buffer = result}}});
            const std::array<std::uint32_t, 4> constants{w, h, slices, first};
            cmd.push_constants(pipeline, constants.data(), sizeof(constants));
            cmd.dispatch(groups(w), groups(h), slices);
            first += w * h * slices;
        }
    }));
    return result;
}

rhi::ImageHandle GpuBench::target(std::uint32_t size) const {
    return device_->create_image({.width = size,
                                  .height = size,
                                  .format = rhi::Format::R8G8B8A8_SRGB,
                                  .usage = rhi::ImageUsage::ColorAttachment |
                                           rhi::ImageUsage::Sampled |
                                           rhi::ImageUsage::TransferSrc});
}

bool GpuBench::draw_into(const rhi::OffscreenRenderingDesc& desc,
                         const std::function<void(rhi::CommandList&)>& record,
                         const std::function<void(rhi::CommandList&)>& before) const {
    return device_->render_frame([&](rhi::CommandList& cmd) {
        if (before) {
            before(cmd);
        }
        cmd.transition_image(desc.color_image, rhi::ResourceState::Undefined,
                             rhi::ResourceState::ColorAttachmentWrite);
        if (desc.depth_image.valid()) {
            cmd.transition_image(desc.depth_image, rhi::ResourceState::Undefined,
                                 rhi::ResourceState::DepthAttachmentWrite);
        }
        cmd.begin_offscreen_rendering(desc);
        record(cmd);
        cmd.end_rendering();
        cmd.transition_image(desc.color_image, rhi::ResourceState::ColorAttachmentWrite,
                             rhi::ResourceState::ShaderReadOnly);
    });
}

std::string
GpuBench::mismatches(rhi::ImageHandle image, std::uint32_t size,
                     const std::function<Rgba(std::uint32_t, std::uint32_t)>& expected) const {
    const std::vector<std::uint8_t> read =
        device_->read_image_rgba8_sync(image, 0, 0, size, size).value_or({});
    REQUIRE(read.size() == std::size_t{size} * size * 4);
    std::string first;
    std::size_t wrong = 0;
    for (std::uint32_t y = 0; y < size; ++y) {
        for (std::uint32_t x = 0; x < size; ++x) {
            const std::size_t at = (std::size_t{y} * size + x) * 4;
            const Rgba actual{read[at], read[at + 1], read[at + 2], read[at + 3]};
            if (!near(actual, expected(x, y)) && ++wrong <= 8) {
                first += " " + std::to_string(x) + "," + std::to_string(y) + "=" +
                         std::to_string(actual[0]) + "/" + std::to_string(actual[1]) + "/" +
                         std::to_string(actual[2]) + "/" + std::to_string(actual[3]);
            }
        }
    }
    return wrong == 0 ? kNone : std::to_string(wrong) + " pixels differ:" + first;
}

ColorQuad color_quad(float left, float top, float right, float bottom,
                     const std::array<float, 4>& color, float depth) {
    return {ColorVertex{{left, top, depth}, color}, ColorVertex{{right, top, depth}, color},
            ColorVertex{{left, bottom, depth}, color}, ColorVertex{{right, bottom, depth}, color}};
}

rhi::GraphicsPipelineDesc color_pipeline(const shader_system::CompiledShader& vertex,
                                         const shader_system::CompiledShader& fragment) {
    rhi::GraphicsPipelineDesc desc{};
    desc.vertex_shader = vertex.module_desc();
    desc.fragment_shader = fragment.module_desc();
    desc.vertex_input = {
        .bindings = {{.binding = 0, .stride = sizeof(ColorVertex)}},
        .attributes = {{.location = 0, .format = rhi::Format::R32G32B32_SFLOAT, .offset = 0},
                       {.location = 1,
                        .format = rhi::Format::R32G32B32A32_SFLOAT,
                        .offset = offsetof(ColorVertex, color)}}};
    desc.color_attachment_format = rhi::Format::R8G8B8A8_SRGB;
    return desc;
}

} // namespace aurore::test
