#pragma once

// The pipeline states and push constants that every surface shares: meshes, terrain, plants, grass.

#include <aurore/gpu_layouts/frame.hpp>
#include <aurore/render_graph/pass.hpp>
#include <aurore/rhi/command_list.hpp>
#include <aurore/rhi/pipeline.hpp>
#include <aurore/shader_system/shader_library.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <string_view>

#include "frame_view.hpp"

namespace aurore::scene_renderer {

inline constexpr std::uint32_t kPositionStride = 12;

// The modes of a lit pipeline; a frame uses the one lit_mode() picks. The heatmap returns before
// the shadows are used, so they are compiled out of it. The shadows of the spots have modes of
// their own, so a frame without one shades as if there were none.
struct LitMode {
    bool heatmap = false;
    bool shadows = false; // of the sun
    bool spot_shadows = false;
};
inline constexpr std::array<LitMode, 5> kLitModes{{{.shadows = true},
                                                   {},
                                                   {.heatmap = true},
                                                   {.shadows = true, .spot_shadows = true},
                                                   {.spot_shadows = true}}};
// Whether the frame's view draws the shadow maps of the spots, and its surfaces read them.
[[nodiscard]] bool reads_spot_shadows(const FrameView& frame) noexcept;
[[nodiscard]] std::size_t lit_mode(const FrameView& frame) noexcept;

// The permutations of terrain.frag (0037:T002a) and, with USE_ALPHA_TEST added, textured_mesh.frag.
[[nodiscard]] shader_system::ShaderDefines terrain_frag_defines(LitMode mode, bool entity_id);
[[nodiscard]] shader_system::ShaderDefines lit_frag_defines(LitMode mode, bool entity_id,
                                                            bool alpha_test);

[[nodiscard]] rhi::VertexAttribute attribute(std::uint32_t location, std::uint32_t binding,
                                             rhi::Format format, std::uint32_t offset);

// A mesh drawn into the scene pass, without its fragment stage. Streams: 0 = position (12 B),
// 1 = normal/uv/tangent attributes (36 B), 2 = per-instance (96 B).
[[nodiscard]] rhi::GraphicsPipelineDesc lit_pipeline_desc(shader_system::ShaderLibrary& shaders,
                                                          bool entity_id);
// Calls `create` for each lit variant (scene_logic.hpp's lit_variant) and mode (an index into
// kLitModes) of meshes drawn with `vertex_shader`.
void for_each_lit_pipeline(
    shader_system::ShaderLibrary& shaders, std::string_view vertex_shader, bool entity_id,
    const std::function<void(std::size_t variant, std::size_t mode,
                             const rhi::GraphicsPipelineDesc& desc)>& create);

// A mesh's depth-only shadow caster: stream 0 and the model matrix of stream 2. The alpha-tested
// one (0038:T001) adds the UV of stream 1 and a fragment stage that discards cut-out texels.
[[nodiscard]] rhi::GraphicsPipelineDesc caster_pipeline_desc(shader_system::ShaderLibrary& shaders);
[[nodiscard]] rhi::GraphicsPipelineDesc
alpha_caster_pipeline_desc(shader_system::ShaderLibrary& shaders);

// The lit pipelines' push constants for a frame's camera (the per-draw indices left at 0): the
// reverse-Z view-projection (ADR-0036 section 1), and as the depth range the clustered lights'
// [near, cluster_range], which the shader's far_plane field carries.
[[nodiscard]] gpu_layouts::LitPushConstants lit_push_constants(const FrameView& frame);
// Declares that `pass` reads what lights the scene's surfaces.
void read_scene_light(render_graph::PassDesc& pass, const FrameTextures& textures);
// Binds a pipeline that shades the scene's surfaces, with its scene and frame blocks.
void bind_lit_pipeline(rhi::CommandList& cmd, rhi::PipelineHandle pipeline, const FrameView& frame);

} // namespace aurore::scene_renderer
