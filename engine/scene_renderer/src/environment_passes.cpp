#include "environment_passes.hpp"

#include <aurore/gpu_layouts/environment.hpp>
#include <aurore/lighting/environment.hpp>
#include <aurore/rhi/bind_group.hpp>
#include <aurore/scene_renderer/environment_builder.hpp>

namespace aurore::scene_renderer {

void dispatch_brdf_lookup(rhi::CommandList& cmd, rhi::PipelineHandle pipeline,
                          rhi::ImageHandle lookup) {
    const gpu_layouts::BrdfPushConstants push{.size = lighting::kEnvironmentBrdfLookupSize,
                                              .sample_count = kEnvironmentBrdfSamples};
    cmd.bind_pipeline(pipeline);
    cmd.bind_group(pipeline, "pass", {{"destination", rhi::StorageTextureView{.image = lookup}}});
    cmd.push_constants(pipeline, &push, sizeof(push));
    cmd.dispatch(environment_groups(push.size), environment_groups(push.size), 1);
}

void dispatch_cube_downsample(rhi::CommandList& cmd, rhi::PipelineHandle pipeline,
                              rhi::ImageHandle source_cube, std::uint32_t face, std::uint32_t mip) {
    const gpu_layouts::FaceSizePushConstants push{.face_size =
                                                      rhi::sampled_image_mip_extent(face, mip)};
    cmd.bind_pipeline(pipeline);
    cmd.bind_group(pipeline, "pass",
                   {{"source", rhi::SampledTextureView{.image = source_cube, .base_mip = mip - 1}},
                    {"destination", rhi::StorageTextureView{.image = source_cube, .mip = mip}},
                    {"linear_clamp", rhi::StaticSampler::LinearClamp}});
    cmd.push_constants(pipeline, &push, sizeof(push));
    cmd.dispatch(environment_groups(push.face_size), environment_groups(push.face_size),
                 rhi::kCubeFaceCount);
}

void dispatch_prefilter(rhi::CommandList& cmd, rhi::PipelineHandle pipeline,
                        rhi::ImageHandle source_cube, std::uint32_t source_face,
                        rhi::ImageHandle specular, std::uint32_t level, std::uint32_t first_face,
                        std::uint32_t face_count) {
    const std::uint32_t source_mips = rhi::sampled_image_full_chain(source_face, source_face);
    const gpu_layouts::PrefilterPushConstants push{
        .face_size = rhi::sampled_image_mip_extent(lighting::kEnvironmentSpecularFaceSize, level),
        .source_size = source_face,
        .source_mips = source_mips,
        .sample_count = kEnvironmentPrefilterSamples,
        .roughness = static_cast<float>(level) /
                     static_cast<float>(lighting::kEnvironmentSpecularMipCount - 1),
        .first_face = first_face};
    cmd.bind_pipeline(pipeline);
    cmd.bind_group(
        pipeline, "pass",
        {{"source", rhi::SampledTextureView{.image = source_cube, .mip_count = source_mips}},
         {"destination", rhi::StorageTextureView{.image = specular, .mip = level}},
         {"linear_clamp", rhi::StaticSampler::LinearClamp}});
    cmd.push_constants(pipeline, &push, sizeof(push));
    cmd.dispatch(environment_groups(push.face_size), environment_groups(push.face_size),
                 face_count);
}

} // namespace aurore::scene_renderer
