#pragma once

// The dispatches an image's environment (EnvironmentBuilder) and the sky's (SkyEnvironmentFeature)
// share. The caller places the barriers: a source is in ComputeShaderReadOnly, a destination in
// ComputeWrite or ComputeReadWrite.

#include <aurore/rhi/command_list.hpp>
#include <aurore/rhi/descriptor.hpp>
#include <aurore/rhi/handles.hpp>

#include <cstdint>

namespace aurore::scene_renderer {

// The workgroups that cover `edge` invocations: numthreads(8, 8, 1) of every environment shader.
[[nodiscard]] constexpr std::uint32_t environment_groups(std::uint32_t edge) noexcept {
    return (edge + 7) / 8;
}

// The split-sum BRDF lookup into `lookup`, kEnvironmentBrdfLookupSize square.
void dispatch_brdf_lookup(rhi::CommandList& cmd, rhi::PipelineHandle pipeline,
                          rhi::ImageHandle lookup);

// Mip `mip` (at least 1) of a source cube, from the one before it. `face` is the edge of mip 0.
void dispatch_cube_downsample(rhi::CommandList& cmd, rhi::PipelineHandle pipeline,
                              rhi::ImageHandle source_cube, std::uint32_t face, std::uint32_t mip);

// Faces [first_face, first_face + face_count) of level `level` of the prefiltered chain `specular`
// from the whole source cube.
void dispatch_prefilter(rhi::CommandList& cmd, rhi::PipelineHandle pipeline,
                        rhi::ImageHandle source_cube, std::uint32_t source_face,
                        rhi::ImageHandle specular, std::uint32_t level,
                        std::uint32_t first_face = 0,
                        std::uint32_t face_count = rhi::kCubeFaceCount);

} // namespace aurore::scene_renderer
