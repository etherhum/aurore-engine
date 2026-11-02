#include <aurore/core/camera.hpp>
#include <aurore/core/logging.hpp>
#include <aurore/materials/material_instance.hpp>
#include <aurore/platform/application.hpp>
#include <aurore/render_graph/graph.hpp>
#include <aurore/rhi/descriptor.hpp>
#include <aurore/rhi/device.hpp>
#include <aurore/shader_system/hot_reload_watcher.hpp>
#include <aurore/shader_system/reflection.hpp>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <glm/gtc/type_ptr.hpp>
#include <span>
#include <sstream>
#include <vector>

using aurore::platform::Application;
using aurore::platform::Key;
using aurore::platform::WindowDesc;
namespace rhi = aurore::rhi;
namespace rg = aurore::render_graph;
namespace core = aurore::core;

namespace {

struct Vertex {
    float pos[3];
    float uv[2];
    float normal[3];
};

// Cube mesh: 24 vertices (one per face-corner combination, not a shared
// 8-vertex cube) so each face gets correct UV mapping (spec 0003 Q3/T010)
// and, since spec 0007 T002, a correct per-face normal (added for PBR
// lighting - the cube has no per-object model matrix, so these
// object-space normals ARE world-space normals directly, no normal
// matrix needed).
constexpr Vertex kCubeVertices[] = {
    // +Z (front)
    {{-0.5F, -0.5F, 0.5F}, {0.0F, 1.0F}, {0.0F, 0.0F, 1.0F}},
    {{0.5F, -0.5F, 0.5F}, {1.0F, 1.0F}, {0.0F, 0.0F, 1.0F}},
    {{0.5F, 0.5F, 0.5F}, {1.0F, 0.0F}, {0.0F, 0.0F, 1.0F}},
    {{-0.5F, 0.5F, 0.5F}, {0.0F, 0.0F}, {0.0F, 0.0F, 1.0F}},
    // -Z (back)
    {{0.5F, -0.5F, -0.5F}, {0.0F, 1.0F}, {0.0F, 0.0F, -1.0F}},
    {{-0.5F, -0.5F, -0.5F}, {1.0F, 1.0F}, {0.0F, 0.0F, -1.0F}},
    {{-0.5F, 0.5F, -0.5F}, {1.0F, 0.0F}, {0.0F, 0.0F, -1.0F}},
    {{0.5F, 0.5F, -0.5F}, {0.0F, 0.0F}, {0.0F, 0.0F, -1.0F}},
    // -X (left)
    {{-0.5F, -0.5F, -0.5F}, {0.0F, 1.0F}, {-1.0F, 0.0F, 0.0F}},
    {{-0.5F, -0.5F, 0.5F}, {1.0F, 1.0F}, {-1.0F, 0.0F, 0.0F}},
    {{-0.5F, 0.5F, 0.5F}, {1.0F, 0.0F}, {-1.0F, 0.0F, 0.0F}},
    {{-0.5F, 0.5F, -0.5F}, {0.0F, 0.0F}, {-1.0F, 0.0F, 0.0F}},
    // +X (right)
    {{0.5F, -0.5F, 0.5F}, {0.0F, 1.0F}, {1.0F, 0.0F, 0.0F}},
    {{0.5F, -0.5F, -0.5F}, {1.0F, 1.0F}, {1.0F, 0.0F, 0.0F}},
    {{0.5F, 0.5F, -0.5F}, {1.0F, 0.0F}, {1.0F, 0.0F, 0.0F}},
    {{0.5F, 0.5F, 0.5F}, {0.0F, 0.0F}, {1.0F, 0.0F, 0.0F}},
    // +Y (top)
    {{-0.5F, 0.5F, 0.5F}, {0.0F, 1.0F}, {0.0F, 1.0F, 0.0F}},
    {{0.5F, 0.5F, 0.5F}, {1.0F, 1.0F}, {0.0F, 1.0F, 0.0F}},
    {{0.5F, 0.5F, -0.5F}, {1.0F, 0.0F}, {0.0F, 1.0F, 0.0F}},
    {{-0.5F, 0.5F, -0.5F}, {0.0F, 0.0F}, {0.0F, 1.0F, 0.0F}},
    // -Y (bottom)
    {{-0.5F, -0.5F, -0.5F}, {0.0F, 1.0F}, {0.0F, -1.0F, 0.0F}},
    {{0.5F, -0.5F, -0.5F}, {1.0F, 1.0F}, {0.0F, -1.0F, 0.0F}},
    {{0.5F, -0.5F, 0.5F}, {1.0F, 0.0F}, {0.0F, -1.0F, 0.0F}},
    {{-0.5F, -0.5F, 0.5F}, {0.0F, 0.0F}, {0.0F, -1.0F, 0.0F}},
};

constexpr std::uint32_t kCubeIndices[] = {
    0,  1,  2,  2,  3,  0,  // +Z
    4,  5,  6,  6,  7,  4,  // -Z
    8,  9,  10, 10, 11, 8,  // -X
    12, 13, 14, 14, 15, 12, // +X
    16, 17, 18, 18, 19, 16, // +Y
    20, 21, 22, 22, 23, 20, // -Y
};

// Matches the pipeline layout's push constant range exactly (see
// vulkan_pipeline.cpp): offset 0 = mat4 view_projection (64 bytes),
// offset 64 = uint32 bindless_texture_index, offset 68 = uint32
// material_index (spec 0006 T004), offset 72 = 8 bytes padding,
// offset 80 = float3 camera_position (spec 0007 T002 - world-space eye
// position, needed by the BRDF's view vector; vec3 requires 16-byte
// base alignment under std430/push-constant rules, hence starting at
// offset 80 rather than immediately after the 8 bytes of padding at
// offset 72), offset 92 = 4 bytes padding, offset 96 = float3
// camera_forward + offset 108/112 = screen_width/height + offset
// 116/120 = near_plane/far_plane (spec 0008 T010 - used by the
// fragment shader's per-cluster light lookup), offset 124 = 4 bytes
// padding (round up to 16-byte multiple, total 128 bytes - exactly the
// guaranteed minimum, no further headroom).
struct PushConstants {
    float view_projection[16];
    std::uint32_t bindless_texture_index;
    std::uint32_t material_index = 0;
    std::uint32_t _padding[2];
    float camera_position[3] = {0.0F, 0.0F, 0.0F};
    float _padding2 = 0.0F;
    float camera_forward[3] = {0.0F, 0.0F, -1.0F};
    float screen_width = 0.0F;
    float screen_height = 0.0F;
    float near_plane = 0.1F;
    float far_plane = 100.0F;
    float _padding3 = 0.0F;
};
static_assert(sizeof(PushConstants) == 128);

std::vector<std::uint8_t> read_binary_file(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::ate | std::ios::binary);
    if (!file.is_open()) {
        AURORE_LOG_FATAL("Sample", "Failed to open file: {}", path.string());
        throw std::runtime_error("Failed to open file: " + path.string());
    }

    const auto file_size = static_cast<std::size_t>(file.tellg());
    std::vector<std::uint8_t> buffer(file_size);
    file.seekg(0);
    file.read(reinterpret_cast<char*>(buffer.data()), static_cast<std::streamsize>(file_size));
    return buffer;
}

std::filesystem::path find_data_path(const std::string& relative) {
    const std::filesystem::path candidates[] = {
        std::filesystem::path(relative),
        std::filesystem::path("..") / relative,
        std::filesystem::path("../..") / relative,
        std::filesystem::path("../../..") / relative,
    };

    for (const auto& candidate : candidates) {
        if (std::filesystem::exists(candidate)) {
            return candidate;
        }
    }
    return std::filesystem::path(relative);
}

// Shaders are compiled at build time (T005 shader system, per
// ADR-0007) directly into the build tree via AURORE_SHADERS_DIR - not
// copied to the output directory like find_data_path's assets, so a
// dedicated lookup is used instead.
std::filesystem::path find_shader_path(const std::string& filename) {
    return std::filesystem::path(AURORE_SHADERS_DIR) / filename;
}

#if defined(AURORE_SHADER_HOT_RELOAD_ENABLED)
// CompiledShader::spirv is a vector of 32-bit words (matches
// VkShaderModuleCreateInfo's pCode expectations); the RHI's
// ShaderModuleDesc::spirv is a byte span. This view is only used for
// the duration of a single create_graphics_pipeline() call, never
// stored, so there is no lifetime concern beyond the caller keeping
// `words` alive across that call.
std::span<const std::uint8_t> to_byte_span(const std::vector<std::uint32_t>& words) {
    return {reinterpret_cast<const std::uint8_t*>(words.data()),
            words.size() * sizeof(std::uint32_t)};
}
#endif

// Reads the sibling `-reflection-json` sidecar produced alongside a
// compiled shader (cmake/AuroreShaders.cmake, spec 0005 T015) and
// validates that a named shader parameter is bound at the expected
// (set, binding) - replacing an implicit assumption that the shader
// "just happens" to match the RHI's hand-maintained binding index with
// an explicit, reflection-verified guarantee, checked once at startup.
// A mismatch here would previously have silently mis-rendered (exactly
// the class of bug found and fixed in T012) rather than failing
// loudly. Generalized (spec 0006 T008) from its original
// bindless-texture-only form to also validate the material parameter
// storage buffer binding, since both are the exact same shape of check
// against a different (set, binding, parameter name) triple.
void validate_descriptor_binding(const std::filesystem::path& reflection_json_path,
                                 const std::string& parameter_name, std::uint32_t expected_set,
                                 std::uint32_t expected_binding) {
    std::ifstream stream(reflection_json_path);
    if (!stream.is_open()) {
        AURORE_LOG_FATAL("Sample", "Failed to open shader reflection JSON: {}",
                         reflection_json_path.string());
        throw std::runtime_error("Failed to open shader reflection JSON: " +
                                 reflection_json_path.string());
    }
    std::ostringstream buffer;
    buffer << stream.rdbuf();

    const auto reflection = aurore::shader_system::parse_reflection_json(buffer.str());
    const aurore::shader_system::ShaderParameter* param = nullptr;
    for (const auto& p : reflection.parameters) {
        if (p.name == parameter_name) {
            param = &p;
            break;
        }
    }

    if (param == nullptr) {
        AURORE_LOG_FATAL("Sample", "Shader reflection for '{}' has no parameter named '{}'.",
                         reflection_json_path.string(), parameter_name);
        throw std::runtime_error("Shader reflection missing expected parameter: " + parameter_name);
    }

    if (param->set != expected_set || param->binding != expected_binding) {
        AURORE_LOG_FATAL(
            "Sample",
            "Shader '{}' parameter '{}' is bound at set={}, binding={}, but the RHI expects "
            "set={}, binding={}. Update the shader's [[vk::binding(...)]] to match.",
            reflection_json_path.string(), parameter_name, param->set, param->binding, expected_set,
            expected_binding);
        throw std::runtime_error("Shader/RHI descriptor binding mismatch for: " + parameter_name);
    }
}
} // namespace

int main() {
    aurore::core::Log::init();
    AURORE_LOG_INFO("Sample", "Starting Aurore textured_mesh_demo sample (Milestone M3).");

    WindowDesc win_desc;
    win_desc.width = 1280;
    win_desc.height = 720;
    win_desc.title = "Aurore - Textured Mesh Demo (M3)";

    Application app(win_desc);

    rhi::DeviceDesc device_desc{};
    device_desc.native_window_handle = app.window().native_handle();
    device_desc.width = app.window().width();
    device_desc.height = app.window().height();
    device_desc.enable_validation = true;

    auto device = rhi::Device::create(device_desc);

    // Load the debug UV checker texture into the bindless descriptor set.
    // Not const: periodically destroyed and reloaded below (M4 manual
    // validation, spec 0004 T008/T009) to exercise the deferred-deletion
    // path under real GPU load, not just once at shutdown.
    rhi::Texture texture =
        device->create_texture_from_file(find_data_path("assets/textures/debug_uv.png"));
    if (!texture.valid()) {
        AURORE_LOG_FATAL("Sample", "Failed to load debug_uv.png texture.");
        return 1;
    }

    // Load compiled SPIR-V shaders.
    const auto vert_spv =
        read_binary_file(find_shader_path("textured_mesh.vert.slang.INSTANCED_TRANSFORM=0.spv"));
    // textured_mesh.frag.slang has a synthetic USE_ALPHA_TEST permutation
    // (T014, proves the permutation build mechanism end-to-end) - this
    // sample doesn't need alpha testing, so it loads the "off" (0)
    // variant, matching this shader's original/pre-permutation behavior.
    const auto frag_spv = read_binary_file(
        find_shader_path("textured_mesh.frag.slang.DEBUG_HEATMAP=0,ENABLE_SHADOWS=0,ENTITY_ID_"
                         "OUTPUT=0,INSTANCED_TRANSFORM=0,USE_ALPHA_TEST=0.spv"));

    // Reflection-verified binding checks (spec 0005 T015, spec 0006
    // T008): confirms the fragment shader's bindless texture array and
    // material parameter storage buffer are actually bound where the
    // RHI's descriptor set layout expects them, instead of relying on
    // both sides happening to agree by convention.
    validate_descriptor_binding(
        find_shader_path("textured_mesh.frag.slang.DEBUG_HEATMAP=0,ENABLE_SHADOWS=0,ENTITY_ID_"
                         "OUTPUT=0,INSTANCED_TRANSFORM=0,USE_ALPHA_TEST=0.json"),
        "textures", rhi::kBindlessDescriptorSet, rhi::kBindlessDescriptorBinding);
    validate_descriptor_binding(
        find_shader_path("textured_mesh.frag.slang.DEBUG_HEATMAP=0,ENABLE_SHADOWS=0,ENTITY_ID_"
                         "OUTPUT=0,INSTANCED_TRANSFORM=0,USE_ALPHA_TEST=0.json"),
        "materials", rhi::kMaterialBufferDescriptorSet, rhi::kMaterialBufferDescriptorBinding);
    validate_descriptor_binding(
        find_shader_path("textured_mesh.frag.slang.DEBUG_HEATMAP=0,ENABLE_SHADOWS=0,ENTITY_ID_"
                         "OUTPUT=0,INSTANCED_TRANSFORM=0,USE_ALPHA_TEST=0.json"),
        "lights", rhi::kLightBufferDescriptorSet, rhi::kLightBufferDescriptorBinding);

    rhi::GraphicsPipelineDesc pipeline_desc{};
    pipeline_desc.vertex_shader = {
        .stage = rhi::ShaderStage::Vertex,
        .spirv = vert_spv,
        .entry_point = "main",
    };
    pipeline_desc.fragment_shader = {
        .stage = rhi::ShaderStage::Fragment,
        .spirv = frag_spv,
        .entry_point = "main",
    };
    pipeline_desc.vertex_input = {
        .bindings =
            {
                rhi::VertexInputBinding{
                    .binding = 0,
                    .stride = sizeof(Vertex),
                },
            },
        .attributes =
            {
                rhi::VertexAttribute{
                    .location = 0,
                    .binding = 0,
                    .format = rhi::Format::R32G32B32_SFLOAT,
                    .offset = static_cast<std::uint32_t>(offsetof(Vertex, pos)),
                },
                rhi::VertexAttribute{
                    .location = 1,
                    .binding = 0,
                    .format = rhi::Format::R32G32_SFLOAT,
                    .offset = static_cast<std::uint32_t>(offsetof(Vertex, uv)),
                },
                rhi::VertexAttribute{
                    .location = 2,
                    .binding = 0,
                    .format = rhi::Format::R32G32B32_SFLOAT,
                    .offset = static_cast<std::uint32_t>(offsetof(Vertex, normal)),
                },
            },
    };
    pipeline_desc.topology = rhi::PrimitiveTopology::TriangleList;
    pipeline_desc.polygon_mode = rhi::PolygonMode::Fill;
    pipeline_desc.cull_mode = rhi::CullMode::Back;
    pipeline_desc.front_face = rhi::FrontFace::CounterClockwise;
    pipeline_desc.depth_test_enable = true;
    pipeline_desc.depth_write_enable = true;
    pipeline_desc.depth_attachment_format = rhi::Format::D32_SFLOAT;

    // Not const: hot reload (Debug-only, T016) recreates and reassigns
    // this on a successful shader recompile.
    rhi::PipelineHandle pipeline = device->create_graphics_pipeline(pipeline_desc);

#if defined(AURORE_SHADER_HOT_RELOAD_ENABLED)
    // Debug-only shader hot reload (spec 0005 T008/T016): watches the
    // .slang *source* files directly (not the build-tree .spv this
    // sample loaded above) and recompiles+swaps the pipeline whenever
    // one changes on disk. A failed recompile (e.g. a syntax error) is
    // logged and simply keeps the previous, still-working pipeline -
    // never a crash, never a silently broken frame (R5).
    using aurore::shader_system::CompiledShader;
    using aurore::shader_system::HotReloadWatcher;
    using aurore::shader_system::WatchedShader;

    const std::filesystem::path shader_source_dir(AURORE_SHADER_SOURCE_DIR);

    // Rebuilds the graphics pipeline from freshly (re)compiled vertex/
    // fragment SPIR-V, keeping every other pipeline_desc field (vertex
    // input, topology, depth state, ...) unchanged. The old pipeline is
    // destroyed via the RHI's deferred-deletion path (M4) - safe to call
    // immediately even while frames referencing it may still be
    // in-flight, same pattern already used by this sample's periodic
    // texture reload above.
    auto rebuild_pipeline = [&](const CompiledShader& vert, const CompiledShader& frag) {
        rhi::GraphicsPipelineDesc reloaded_desc = pipeline_desc;
        reloaded_desc.vertex_shader.spirv = to_byte_span(vert.spirv);
        reloaded_desc.fragment_shader.spirv = to_byte_span(frag.spirv);
        const rhi::PipelineHandle new_pipeline = device->create_graphics_pipeline(reloaded_desc);
        device->destroy_pipeline(pipeline);
        pipeline = new_pipeline;
        AURORE_LOG_INFO("Sample", "Hot-reloaded shader pipeline.");
    };

    CompiledShader latest_vert;
    CompiledShader latest_frag;

    HotReloadWatcher shader_watcher(
        shader_source_dir, [&](const std::filesystem::path&, CompiledShader compiled) {
            if (compiled.stage == aurore::shader_system::ShaderStage::Vertex) {
                latest_vert = std::move(compiled);
            } else {
                latest_frag = std::move(compiled);
            }
            rebuild_pipeline(latest_vert, latest_frag);
        });

    WatchedShader watched_vert;
    watched_vert.source_path = shader_source_dir / "textured_mesh.vert.slang";
    watched_vert.stage = aurore::shader_system::ShaderStage::Vertex;
    latest_vert = shader_watcher.watch(watched_vert);

    WatchedShader watched_frag;
    watched_frag.source_path = shader_source_dir / "textured_mesh.frag.slang";
    watched_frag.stage = aurore::shader_system::ShaderStage::Fragment;
    // Matches the USE_ALPHA_TEST=0 variant loaded above (T014) - hot
    // reload keeps the same permutation, it does not need to explore
    // others.
    watched_frag.defines = {{"USE_ALPHA_TEST", "0"}};
    latest_frag = shader_watcher.watch(watched_frag);
#endif

    // Vertex/index buffers.
    rhi::BufferDesc vbo_desc{};
    vbo_desc.size = sizeof(kCubeVertices);
    vbo_desc.usage = rhi::BufferUsage::VertexBuffer | rhi::BufferUsage::TransferDst;
    vbo_desc.memory = rhi::MemoryUsage::GpuOnly;
    const rhi::BufferHandle vertex_buffer = device->create_buffer(vbo_desc);
    device->upload_buffer_data(vertex_buffer, 0, kCubeVertices, sizeof(kCubeVertices));

    rhi::BufferDesc ibo_desc{};
    ibo_desc.size = sizeof(kCubeIndices);
    ibo_desc.usage = rhi::BufferUsage::IndexBuffer | rhi::BufferUsage::TransferDst;
    ibo_desc.memory = rhi::MemoryUsage::GpuOnly;
    const rhi::BufferHandle index_buffer = device->create_buffer(ibo_desc);
    device->upload_buffer_data(index_buffer, 0, kCubeIndices, sizeof(kCubeIndices));

    // Materials (spec 0006, R6): two distinct MaterialInstances sharing
    // this one pipeline, proving material_index actually selects
    // distinct GPU-side data per draw call. Split the cube's 6 faces
    // (36 indices) into two draw calls of 3 faces each (18 indices,
    // via draw_indexed's first_index) rather than adding a second mesh
    // position/model-matrix - deliberately the smallest change that
    // still proves R6's "two objects, one pipeline, distinct materials
    // visible in the same frame" requirement (no per-object transform
    // exists in this sample's push constant yet, and adding one is out
    // of scope for spec 0006 - see plan.md's sample integration notes).
    constexpr std::uint32_t kIndicesPerFace = 6;
    constexpr std::uint32_t kFacesPerMaterial = 3;
    constexpr std::uint32_t kIndicesPerMaterial = kIndicesPerFace * kFacesPerMaterial;
    static_assert(std::size(kCubeIndices) == kIndicesPerMaterial * 2);

    using aurore::materials::MaterialInstance;
    using aurore::materials::MaterialParams;

    MaterialParams params_a{};
    params_a.albedo[0] = 1.0F;
    params_a.albedo[1] = 0.35F;
    params_a.albedo[2] = 0.35F;
    params_a.albedo[3] = 1.0F;
    MaterialInstance material_a(*device, pipeline, params_a);

    MaterialParams params_b{};
    params_b.albedo[0] = 0.35F;
    params_b.albedo[1] = 0.55F;
    params_b.albedo[2] = 1.0F;
    params_b.albedo[3] = 1.0F;
    MaterialInstance material_b(*device, pipeline, params_b);

    // Transient depth resource (T008): allocated once, reallocated only
    // when the swapchain resizes, not per frame.
    rhi::ImageHandle depth_image{};
    int depth_width = 0;
    int depth_height = 0;
    // Tracks the depth image's actual ResourceState across frames — the
    // render graph is rebuilt every frame (no caching, per plan.md) but
    // the underlying GPU resource's state persists between frames, so
    // the graph must be told the real prior state rather than assuming
    // Undefined every time (a stale assumption here produces a
    // WRITE_AFTER_WRITE hazard: the barrier's srcStageMask/srcAccessMask
    // would not protect the previous frame's actual depth-attachment
    // write).
    rhi::ResourceState depth_state = rhi::ResourceState::Undefined;

    auto recreate_depth_image_if_needed = [&](int width, int height) {
        // Guard against a zero-sized window (e.g. minimized) - creating
        // a 0x0 image is invalid and fails with
        // VK_ERROR_INITIALIZATION_FAILED. Keep the existing depth image
        // (if any) until a real size is reported again; render_frame()
        // already skips rendering entirely while the window is
        // zero-sized (see VulkanDevice::render_frame), so leaving the
        // old depth image around briefly is harmless.
        if (width <= 0 || height <= 0) {
            return;
        }
        if (depth_image.valid() && depth_width == width && depth_height == height) {
            return;
        }
        if (depth_image.valid()) {
            device->destroy_image(depth_image);
        }
        rhi::ImageDesc depth_desc{};
        depth_desc.width = static_cast<std::uint32_t>(width);
        depth_desc.height = static_cast<std::uint32_t>(height);
        depth_desc.format = rhi::Format::D32_SFLOAT;
        depth_desc.usage = rhi::ImageUsage::DepthStencilAttachment;
        depth_desc.memory = rhi::MemoryUsage::GpuOnly;
        depth_image = device->create_image(depth_desc);
        depth_width = width;
        depth_height = height;
        depth_state = rhi::ResourceState::Undefined;
    };

    recreate_depth_image_if_needed(app.window().width(), app.window().height());

    core::Camera camera{};
    camera.position = core::Vec3{2.0F, 1.5F, 3.0F};
    camera.target = core::Vec3{0.0F, 0.0F, 0.0F};
    camera.aspect =
        static_cast<float>(app.window().width()) / static_cast<float>(app.window().height());

    int last_width = app.window().width();
    int last_height = app.window().height();
    float elapsed_seconds = 0.0F;

    // M4 manual validation (spec 0004 T008/T009): destroy and reload the
    // debug texture on a fixed cadence WHILE the render loop keeps
    // running (frames actively in flight), not just once at shutdown —
    // the direct empirical exercise of TD-0002's fix (fence-gated
    // deferred deletion). Every reload allocates a fresh bindless slot;
    // if the old slot/image were destroyed synchronously instead of
    // deferred, a still in-flight command buffer sampling the old slot
    // would be a validation-layer-visible use-after-free.
    constexpr float kTextureReloadIntervalSeconds = 1.5F;
    float time_since_last_reload = 0.0F;

    // M6 manual validation (spec 0006 T010): destroy and recreate a
    // MaterialInstance on a fixed cadence WHILE the render loop keeps
    // running (frames actively in flight) - the direct empirical
    // exercise of R4's deferred-slot-free hazard (same class as
    // TD-0002/M4's texture reload above, applied to material slots
    // instead of bindless texture slots). Alternates material_b
    // between two colors each cycle so the effect is also visible, not
    // just crash-free.
    constexpr float kMaterialRecreateIntervalSeconds = 1.0F;
    float time_since_last_material_recreate = 0.0F;
    bool material_b_variant = false;

    app.run([&](float delta_seconds) {
#if defined(AURORE_SHADER_HOT_RELOAD_ENABLED)
        // Drains completed shader reloads and swaps the pipeline (T016);
        // compilation has already finished on the watcher thread.
        shader_watcher.poll();
#endif
        const auto& input = app.input().state();
        if (input.was_pressed(Key::Escape)) {
            AURORE_LOG_INFO("Sample", "Escape pressed, closing.");
            app.window().request_close();
            return;
        }

        elapsed_seconds += delta_seconds;

        // M4 manual validation: destroy + recreate the texture on a
        // fixed cadence while frames are actively in flight (T008/T009).
        time_since_last_reload += delta_seconds;
        if (time_since_last_reload >= kTextureReloadIntervalSeconds) {
            time_since_last_reload = 0.0F;
            device->destroy_texture(texture);
            texture =
                device->create_texture_from_file(find_data_path("assets/textures/debug_uv.png"));
            if (!texture.valid()) {
                AURORE_LOG_FATAL("Sample", "Failed to reload debug_uv.png texture.");
                app.window().request_close();
                return;
            }
        }

        const int cur_width = app.window().width();
        const int cur_height = app.window().height();
        if (cur_width != last_width || cur_height != last_height) {
            last_width = cur_width;
            last_height = cur_height;
            device->resize_swapchain(cur_width, cur_height);
            recreate_depth_image_if_needed(cur_width, cur_height);
            camera.aspect =
                static_cast<float>(cur_width) / static_cast<float>(cur_height > 0 ? cur_height : 1);
        }

        // M6 manual validation (spec 0006 T010): destroy + recreate
        // material_b on a fixed cadence while frames are actively in
        // flight - mirrors the texture reload loop above but for the
        // material parameter slot (R4).
        time_since_last_material_recreate += delta_seconds;
        if (time_since_last_material_recreate >= kMaterialRecreateIntervalSeconds) {
            time_since_last_material_recreate = 0.0F;
            material_b_variant = !material_b_variant;
            MaterialParams next_params_b = params_b;
            if (material_b_variant) {
                next_params_b.albedo[0] = 0.9F;
                next_params_b.albedo[1] = 0.85F;
                next_params_b.albedo[2] = 0.15F;
            }
            material_b = MaterialInstance(*device, pipeline, next_params_b);
        }

        // Trivial fixed orbit so multiple faces are visible and depth
        // testing is clearly exercised (spec 0003 R6, no input-driven
        // camera controller required).
        const float radius = 3.6F;
        camera.position = core::Vec3{
            radius * std::cos(elapsed_seconds * 0.5F),
            1.5F,
            radius * std::sin(elapsed_seconds * 0.5F),
        };

        const core::Mat4 view_projection = camera.view_projection();
        const core::Vec3 camera_forward_vec = core::normalize(camera.target - camera.position);

        device->render_frame([&](rhi::CommandList& cmd) {
            rg::RenderGraph graph;
            const rg::GraphImageHandle color =
                graph.import_swapchain_image(rhi::ResourceState::ColorAttachmentWrite);
            const rg::GraphImageHandle depth = graph.import_resource(depth_image, depth_state);

            rg::PassDesc color_depth_pass{};
            color_depth_pass.name = "color_depth";
            color_depth_pass.writes = {
                {.resource = color, .usage = rg::Usage::ColorAttachment, .layer = std::nullopt},
                {.resource = depth, .usage = rg::Usage::DepthAttachment, .layer = std::nullopt},
            };
            color_depth_pass.execute = [&](rhi::CommandList& c) {
                const float clear_color[4] = {0.05F, 0.05F, 0.08F, 1.0F};
                c.begin_rendering(clear_color, depth_image, 1.0F);
                c.bind_pipeline(pipeline);

                c.bind_vertex_buffer(vertex_buffer);
                c.bind_index_buffer(index_buffer);

                // Two draw calls, one per material (R6) - same pipeline,
                // same vertex/index buffers, only material_index (and
                // therefore which half of the cube's faces) differs.
                PushConstants push_a{};
                std::memcpy(push_a.view_projection, glm::value_ptr(view_projection),
                            sizeof(push_a.view_projection));
                push_a.bindless_texture_index = texture.bindless_index;
                push_a.material_index = material_a.material_index();
                push_a.camera_position[0] = camera.position.x;
                push_a.camera_position[1] = camera.position.y;
                push_a.camera_position[2] = camera.position.z;
                push_a.camera_forward[0] = camera_forward_vec.x;
                push_a.camera_forward[1] = camera_forward_vec.y;
                push_a.camera_forward[2] = camera_forward_vec.z;
                push_a.screen_width = static_cast<float>(cur_width);
                push_a.screen_height = static_cast<float>(cur_height);
                push_a.near_plane = camera.near_plane;
                push_a.far_plane = camera.far_plane;
                c.push_constants(pipeline, &push_a, sizeof(push_a));
                c.draw_indexed(kIndicesPerMaterial, 0);

                PushConstants push_b{};
                std::memcpy(push_b.view_projection, glm::value_ptr(view_projection),
                            sizeof(push_b.view_projection));
                push_b.bindless_texture_index = texture.bindless_index;
                push_b.material_index = material_b.material_index();
                push_b.camera_position[0] = camera.position.x;
                push_b.camera_position[1] = camera.position.y;
                push_b.camera_position[2] = camera.position.z;
                push_b.camera_forward[0] = camera_forward_vec.x;
                push_b.camera_forward[1] = camera_forward_vec.y;
                push_b.camera_forward[2] = camera_forward_vec.z;
                push_b.screen_width = static_cast<float>(cur_width);
                push_b.screen_height = static_cast<float>(cur_height);
                push_b.near_plane = camera.near_plane;
                push_b.far_plane = camera.far_plane;
                c.push_constants(pipeline, &push_b, sizeof(push_b));
                c.draw_indexed(kIndicesPerMaterial, kIndicesPerMaterial);

                c.end_rendering();
            };
            graph.add_pass(std::move(color_depth_pass));

            // "Present" is a sink pass representing the swapchain hand-off
            // (spec 0003 R1). The actual Undefined->ColorAttachmentWrite
            // and ColorAttachmentWrite->PresentSrc swapchain transitions
            // are still placed by Device::render_frame (RHI-level, not
            // application code) around this whole callback — this pass
            // reads the color image in its already-current state (no
            // additional barrier is derived, since the state doesn't
            // change) purely to make the graph's two-pass structure
            // explicit, per spec 0003's acceptance criteria.
            rg::PassDesc present_pass{};
            present_pass.name = "present";
            present_pass.reads = {
                {.resource = color, .usage = rg::Usage::ColorAttachment, .layer = std::nullopt},
            };
            present_pass.execute = [](rhi::CommandList&) {};
            graph.add_pass(std::move(present_pass));

            graph.compile();
            graph.execute(cmd);

            // The depth pass always transitions to DepthAttachmentWrite
            // and nothing after it changes that — persist this across
            // frames (see depth_state's declaration comment above).
            depth_state = rhi::ResourceState::DepthAttachmentWrite;
        });
    });

    // Clean shutdown in dependency order.
    device->wait_idle();
    device->destroy_image(depth_image);
    device->destroy_buffer(index_buffer);
    device->destroy_buffer(vertex_buffer);
    device->destroy_pipeline(pipeline);
    device->destroy_texture(texture);

    AURORE_LOG_INFO("Sample", "Textured mesh demo exiting cleanly.");
    return 0;
}
