#include "scene_draws.hpp"

#include <aurore/ecs/components.hpp>
#include <aurore/ecs/view.hpp>
#include <aurore/scene/world_transform.hpp>

#include "demo_color.hpp"

namespace aurore::editor {

std::uint32_t instance_flags(ViewMode mode) noexcept {
    return mode == ViewMode::Unlit ? scene_renderer::kInstanceFlagUnlit : 0U;
}

bool shadows_for_view(ViewMode mode, bool sun_casts_shadows) noexcept {
    return mode == ViewMode::Lit && sun_casts_shadows;
}

void collect_scene_draws(ecs::Registry& registry, const assets::AssetManager& assets, ViewMode mode,
                         const DrawMaterial& material, std::vector<scene_renderer::Draw>& out) {
    out.clear();
    const std::uint32_t flags = instance_flags(mode);
    for (auto [entity, transform, mesh_renderer, color] :
         ecs::View<ecs::Transform, ecs::MeshRenderer, DemoColor>(registry)) {
        static_cast<void>(transform);
        if (!registry.has<scene::WorldTransform>(entity)) {
            continue;
        }
        // A mesh id not loaded this session is a documented gap, not a crash: nothing is drawn.
        const assets::MeshAsset* mesh = assets.find(mesh_renderer.mesh);
        if (mesh == nullptr) {
            continue;
        }
        // An imported model draws the sub-mesh whose range starts at first_index; a reference
        // that selects none draws nothing (ADR-0019), never a different range.
        const std::optional<assets::SubMesh> sub_mesh =
            assets::find_sub_mesh(*mesh, mesh_renderer.first_index);
        if (!sub_mesh) {
            continue;
        }

        scene_renderer::Draw draw;
        draw.position_buffer = mesh->vertex_buffer;
        draw.attribute_buffer = mesh->attribute_buffer;
        draw.index_buffer = mesh->index_buffer;
        draw.first_index = sub_mesh->first_index;
        draw.index_count = sub_mesh->index_count;
        draw.model = registry.get<scene::WorldTransform>(entity).matrix;
        draw.color = {color.r, color.g, color.b, 1.0F};
        draw.entity_index = entity.index;
        draw.entity_generation = entity.generation;
        draw.flags = flags;
        draw.material_index = material.material_index;
        draw.bindless_texture_index = material.bindless_texture_index;
        out.push_back(draw);
    }
}

std::optional<ViewMode> choose_rendered_view(const std::array<ViewState, kViewCount>& views,
                                             std::optional<ViewMode> previous) noexcept {
    const auto state = [&](ViewMode mode) -> const ViewState& {
        return views[static_cast<std::size_t>(mode)];
    };
    constexpr std::array<ViewMode, kViewCount> kOrder = {ViewMode::Unlit, ViewMode::Lit};

    for (const ViewMode mode : kOrder) {
        if (state(mode).visible && state(mode).hovered) {
            return mode;
        }
    }
    if (previous.has_value() && state(*previous).visible) {
        return previous;
    }
    for (const ViewMode mode : kOrder) {
        if (state(mode).visible) {
            return mode;
        }
    }
    return std::nullopt;
}

} // namespace aurore::editor
