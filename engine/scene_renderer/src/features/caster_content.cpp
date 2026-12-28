#include "caster_content.hpp"

#include <algorithm>
#include <span>

namespace aurore::scene_renderer {

CastersInView casters_in_view(const FrameView& frame, const FrameInput& input,
                              const core::Mat4& view_projection, bool depth_planes) {
    CastersInView found;
    CasterContent& content = found.content;
    bool masked = false;
    std::uint32_t posed = kNotSkinned; // the parts of a model follow each other
    for (std::size_t i = 0; i < frame.plan.draws.size(); ++i) {
        const Draw& draw = frame.plan.draws[i];
        // The editor's own markers cast no shadow.
        if (!draw.casts_shadow ||
            (draw.bounds.valid && box_outside_view(view_projection * draw.model, draw.bounds.min,
                                                   draw.bounds.max, depth_planes))) {
            continue;
        }
        found.draws.push_back(i);
        masked |= draw.alpha_masked;
        content.meshes.push_back(
            {.position_buffer = draw.position_buffer,
             .index_buffer = draw.index_buffer,
             .first_index = draw.first_index,
             .index_count = draw.index_count,
             .material_index = draw.alpha_masked ? draw.material_index : 0U,
             .texture_index = draw.alpha_masked ? draw.bindless_texture_index : 0U,
             .model = draw.model});
        if (draw.skinned != posed && draw.skinned < input.skinned.size()) {
            posed = draw.skinned;
            const std::span<const core::Mat4> joints = input.skinned[posed].joints;
            found.pose.insert(found.pose.end(), joints.begin(), joints.end());
        }
    }
    if (input.vegetation != nullptr) {
        content.plants_revision = input.vegetation->revision;
        masked |= std::ranges::any_of(input.vegetation->draws, &VegetationDrawInput::alpha_masked);
    }
    if (masked) {
        const std::span<const std::byte> bytes = std::as_bytes(input.materials);
        content.materials.assign(bytes.begin(), bytes.end());
    }
    return found;
}

} // namespace aurore::scene_renderer
