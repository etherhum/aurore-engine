#include "model_preview.hpp"

#include <algorithm>
#include <cmath>
#include <glm/gtc/quaternion.hpp>

namespace aurore::editor {

namespace {

struct Box {
    core::Vec3 min{0.0F};
    core::Vec3 max{0.0F};
    bool any = false;
};

[[nodiscard]] bool finite(const core::Vec3& v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

// Grows `box` by the eight corners of `bounds` through `model`; skipped when the
// bounds are invalid or any transformed corner is non-finite.
void grow(Box& box, const assets::MeshBounds& bounds, const core::Mat4& model) {
    if (!bounds.valid || !finite(bounds.min) || !finite(bounds.max)) {
        return;
    }
    core::Vec3 lo{0.0F};
    core::Vec3 hi{0.0F};
    for (int i = 0; i < 8; ++i) {
        const core::Vec3 local{(i & 1) != 0 ? bounds.max.x : bounds.min.x,
                               (i & 2) != 0 ? bounds.max.y : bounds.min.y,
                               (i & 4) != 0 ? bounds.max.z : bounds.min.z};
        const core::Vec3 p{model * glm::vec4(local, 1.0F)};
        if (!finite(p)) {
            return;
        }
        lo = i == 0 ? p : glm::min(lo, p);
        hi = i == 0 ? p : glm::max(hi, p);
    }
    box.min = box.any ? glm::min(box.min, lo) : lo;
    box.max = box.any ? glm::max(box.max, hi) : hi;
    box.any = true;
}

void add_draw(ModelPreview& plan, Box& box, const assets::SubMesh& range, const core::Mat4& model) {
    if (range.index_count == 0) {
        return;
    }
    plan.draws.push_back(
        {.first_index = range.first_index, .index_count = range.index_count, .model = model});
    grow(box, range.bounds, model);
}

} // namespace

std::optional<ModelPreview> plan_model_preview(const assets::MeshAsset& mesh,
                                               const std::vector<assets::ModelNode>* nodes) {
    ModelPreview plan;
    Box box;
    const core::Mat4 identity{1.0F};

    if (nodes == nullptr || nodes->empty()) {
        if (mesh.sub_meshes.empty()) {
            if (const auto legacy = assets::find_sub_mesh(mesh, 0)) {
                add_draw(plan, box, *legacy, identity);
            }
        } else {
            for (const assets::SubMesh& sub : mesh.sub_meshes) {
                add_draw(plan, box, sub, identity);
            }
        }
    } else {
        std::vector<core::Mat4> world(nodes->size(), identity);
        std::vector<bool> usable(nodes->size(), false);
        for (std::size_t i = 0; i < nodes->size(); ++i) {
            const assets::ModelNode& node = (*nodes)[i];
            core::Mat4 parent_world = identity;
            if (node.parent >= 0) {
                const auto parent = static_cast<std::size_t>(node.parent);
                if (parent >= i || !usable[parent]) {
                    continue;
                }
                parent_world = world[parent];
            }
            world[i] = parent_world * glm::translate(core::Mat4{1.0F}, node.translation) *
                       glm::mat4_cast(node.rotation) * glm::scale(core::Mat4{1.0F}, node.scale);
            usable[i] = true;
            for (const std::uint32_t index : node.sub_meshes) {
                if (index < mesh.sub_meshes.size()) {
                    add_draw(plan, box, mesh.sub_meshes[index], world[i]);
                }
            }
        }
    }

    if (plan.draws.empty() || !box.any) {
        return std::nullopt;
    }
    plan.center = (box.min + box.max) * 0.5F;
    plan.radius = glm::length(box.max - box.min) * 0.5F;
    if (!finite(plan.center) || !std::isfinite(plan.radius)) {
        return std::nullopt;
    }
    return plan;
}

} // namespace aurore::editor
