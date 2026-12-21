#include "asset_preview.hpp"

#include <aurore/core/logging.hpp>
#include <aurore/render_graph/graph.hpp>
#include <aurore/rhi/vulkan_native_handles.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <exception>
#include <glm/geometric.hpp>
#include <imgui_impl_vulkan.h>
#include <numbers>
#include <string>
#include <utility>

#include "builtin_assets.hpp"
#include "frame_selection.hpp"
#include "model_preview.hpp"

namespace aurore::editor {

namespace {

constexpr float kPreviewFovRadians = 40.0F * std::numbers::pi_v<float> / 180.0F;
constexpr float kMinPreviewDistance = 0.1F;
constexpr float kMaxPreviewDistance = 1.0e5F;
constexpr float kNearFraction = 0.01F;
constexpr std::array<float, 3> kPreviewClearColor = {0.05F, 0.05F, 0.06F};
// The sphere and the quad are fitted by their bounding sphere (radius 0.5 and 0.5 * sqrt(2)).
constexpr float kSphereRadius = 0.5F;
constexpr float kQuadRadius = 0.70710678F;
// The viewing direction of a material and a mesh preview (from the target toward the camera).
constexpr core::Vec3 kPreviewDirection{0.55F, 0.35F, 1.0F};
constexpr core::Vec3 kFacingDirection{0.0F, 0.0F, 1.0F};

[[nodiscard]] ImTextureID imgui_texture(VkDescriptorSet set) {
    return static_cast<ImTextureID>(reinterpret_cast<std::uintptr_t>(set));
}

// The camera frames the whole preview, so a draw carries no bounds to cull with.
scene_renderer::Draw make_draw(const assets::MeshAsset& mesh, std::uint32_t first_index,
                               std::uint32_t index_count, const core::Mat4& model,
                               std::uint32_t flags, std::uint32_t material_index,
                               std::uint32_t texture_index) {
    scene_renderer::Draw draw;
    draw.position_buffer = mesh.vertex_buffer;
    draw.attribute_buffer = mesh.attribute_buffer;
    draw.index_buffer = mesh.index_buffer;
    draw.first_index = first_index;
    draw.index_count = index_count;
    draw.model = model;
    draw.flags = flags;
    draw.casts_shadow = false;
    draw.material_index = material_index;
    draw.bindless_texture_index = texture_index;
    return draw;
}

} // namespace

AssetPreview::AssetPreview(rhi::Device& device, residency::ResidencyManager& residency,
                           const DrawMaterial& plain_material)
    : device_(device), residency_(residency), plain_material_(plain_material),
      thumbnails_(ThumbnailCache::kDefaultCapacity) {
    scene_renderer::SceneRendererDesc desc;
    desc.color_format = rhi::Format::R8G8B8A8_SRGB;
    desc.entity_id_output = false;
    desc.light_culling = false;
    desc.shadows = false;
    desc.atmosphere = false;
    // One preview is drawn per frame, a model has at most a few hundred sub-meshes.
    desc.instance_capacity = 64;
    renderer_ = std::make_unique<scene_renderer::SceneRenderer>(device_, desc);
}

AssetPreview::~AssetPreview() {
    // The sets may still be sampled by frames in flight, so everything waits once here.
    device_.wait_idle();
    clear();
    release_retired(true);
}

bool AssetPreview::ensure_target(Target& target, std::uint32_t extent) {
    if (target.image.valid() && target.set != VK_NULL_HANDLE) {
        return true;
    }
    rhi::ImageHandle image{};
    try {
        rhi::ImageDesc desc{};
        desc.width = extent;
        desc.height = extent;
        desc.format = rhi::Format::R8G8B8A8_SRGB;
        desc.usage = rhi::ImageUsage::ColorAttachment | rhi::ImageUsage::Sampled;
        desc.memory = rhi::MemoryUsage::GpuOnly;
        image = device_.create_image(desc);
        const VkImageView view = rhi::vulkan::image_view_handle(device_, image);
        const VkDescriptorSet set =
            ImGui_ImplVulkan_AddTexture(view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        if (set == VK_NULL_HANDLE) {
            throw std::runtime_error("ImGui could not allocate a descriptor set");
        }
        target = Target{.image = image, .set = set, .rendered = false};
        return true;
    } catch (const std::exception& e) {
        if (image.valid()) {
            device_.destroy_image(image);
        }
        AURORE_LOG_WARN("Editor", "Cannot create a preview image: {}", e.what());
        return false;
    }
}

void AssetPreview::retire(Target& target) {
    if (target.set != VK_NULL_HANDLE) {
        state_.retire(reinterpret_cast<std::uintptr_t>(target.set));
    }
    if (target.image.valid()) {
        device_.destroy_image(target.image); // deferred by the device
    }
    target = Target{};
}

void AssetPreview::release_retired(bool everything) {
    for (const std::uintptr_t handle : state_.take_releasable(everything)) {
        ImGui_ImplVulkan_RemoveTexture(reinterpret_cast<VkDescriptorSet>(handle));
    }
}

void AssetPreview::clear() {
    job_.reset();
    let_go();
    for (Target& target : thumbnails_) {
        retire(target);
    }
    retire(pane_target_);
    state_.clear();
}

void AssetPreview::begin_frame(const assets::AssetCatalog& catalog) {
    // A material edited through the material-authoring path (or its undo/redo) is stale.
    const std::vector<core::AssetId> updated = residency_.take_updated_materials();
    state_.begin_frame(
        catalog.revision(), [&](core::AssetId id) { return catalog.find(id) != nullptr; }, updated);
}

PreviewImage AssetPreview::image_of(const Target& target, ThumbnailState state) const {
    if (state == ThumbnailState::Ready && target.set != VK_NULL_HANDLE) {
        return {.texture = imgui_texture(target.set), .state = ThumbnailState::Ready};
    }
    return {.texture = 0,
            .state = state == ThumbnailState::Ready ? ThumbnailState::Pending : state};
}

PreviewImage AssetPreview::thumbnail(const PreviewKey& key) {
    const ThumbnailLookup lookup = state_.cache().touch(key);
    if (!lookup.slot) {
        return {};
    }
    return image_of(thumbnails_[*lookup.slot], lookup.state);
}

PreviewImage AssetPreview::pane(const std::optional<PreviewKey>& key) {
    state_.select_pane(key);
    if (!state_.pane().key) {
        return {};
    }
    return image_of(pane_target_, state_.pane().state);
}

void AssetPreview::mark_failed(const Job& job) {
    state_.fail(NextPreview{.key = job.key, .is_pane = job.is_pane, .slot = 0});
}

void AssetPreview::let_go() {
    held_key_.reset();
    held_ = {};
}

AssetPreview::Build AssetPreview::build(const PreviewKey& key) {
    draws_.clear();
    if (held_key_ != key) {
        constexpr auto kPreview = residency::Priority::Preview;
        switch (key.kind) {
        case assets::AssetKind::Material:
            held_ = residency_.request_material(key.id, kPreview);
            break;
        case assets::AssetKind::Texture:
            held_ = residency_.request_texture(key.id, assets::TextureRole::Color, kPreview);
            break;
        case assets::AssetKind::Environment:
            held_ = residency_.request_environment_thumbnail(key.id, kPreview);
            break;
        case assets::AssetKind::Mesh:
            held_ = residency_.request_mesh(key.id, kPreview);
            break;
        }
        held_key_ = key;
    }
    const auto frame = [&](const core::Vec3& center, float radius, const core::Vec3& direction) {
        const FrameCamera facts{.vertical_fov_radians = kPreviewFovRadians,
                                .aspect = 1.0F,
                                .min_distance = kMinPreviewDistance,
                                .max_distance = kMaxPreviewDistance};
        const std::optional<FrameFit> fit = fit_sphere(center, radius, facts);
        if (!fit) {
            return false;
        }
        camera_ = core::Camera{};
        camera_.target = fit->target;
        camera_.position = fit->target + glm::normalize(direction) * fit->distance;
        camera_.fov_radians = kPreviewFovRadians;
        camera_.aspect = 1.0F;
        camera_.near_plane = std::max(kNearFraction, fit->distance - radius * 1.5F);
        camera_.far_plane = fit->distance + radius * 1.5F + 1.0F;
        return true;
    };
    const auto fail = [&](const std::string& why) {
        AURORE_LOG_WARN("Editor", "Cannot preview asset {}: {}", key.id.to_string(), why);
        return Build::Failed;
    };

    // Why the asset failed, or nothing while it loads.
    const auto unavailable = [&](const auto& handle) {
        return handle.state() == residency::State::Failed ? fail(handle.failure().detail)
                                                          : Build::Loading;
    };

    switch (key.kind) {
    case assets::AssetKind::Material: {
        const residency::MeshHandle sphere = residency_.find_mesh(builtin_preview_sphere_id());
        if (!sphere) {
            return fail("the preview sphere is not registered");
        }
        const auto& handle = std::get<residency::MaterialHandle>(held_);
        const residency::MaterialResource* resource = handle.get();
        if (resource == nullptr) {
            return unavailable(handle);
        }
        if (!resource->complete) {
            return Build::Loading;
        }
        const residency::ResidentMaterial& material = *resource->material;
        const assets::MeshAsset& mesh = sphere.get()->mesh;
        draws_.push_back(make_draw(
            mesh, 0, mesh.index_count, core::Mat4{1.0F}, scene_renderer::kInstanceFlagPreviewRig,
            material.instance.material_index(), plain_material_.bindless_texture_index));
        draws_.back().alpha_masked = material.asset.alpha_mode == assets::AlphaMode::Mask;
        draws_.back().double_sided = material.asset.double_sided;
        return frame(core::Vec3{0.0F}, kSphereRadius, kPreviewDirection) ? Build::Ready
                                                                         : fail("cannot frame it");
    }
    case assets::AssetKind::Texture:
    case assets::AssetKind::Environment: {
        const residency::MeshHandle quad = residency_.find_mesh(builtin_preview_quad_id());
        if (!quad) {
            return fail("the preview quad is not registered");
        }
        const auto& handle = std::get<residency::TextureHandle>(held_);
        const residency::TextureResource* texture = handle.get();
        if (texture == nullptr) {
            return unavailable(handle);
        }
        // Shown unlit through the plain material, stretched over the unit quad. An environment is
        // its tone-mapped, letterboxed thumbnail (ADR-0023 section 2).
        const assets::MeshAsset& mesh = quad.get()->mesh;
        draws_.push_back(make_draw(
            mesh, 0, mesh.index_count, core::Mat4{1.0F}, scene_renderer::kInstanceFlagUnlit,
            plain_material_.material_index, texture->texture.bindless_index));
        return frame(core::Vec3{0.0F}, kQuadRadius, kFacingDirection) ? Build::Ready
                                                                      : fail("cannot frame it");
    }
    case assets::AssetKind::Mesh: {
        const auto& handle = std::get<residency::MeshHandle>(held_);
        const residency::MeshResource* resource = handle.get();
        if (resource == nullptr) {
            return unavailable(handle);
        }
        const assets::MeshAsset& mesh = resource->mesh;
        const std::optional<ModelPreview> plan =
            plan_model_preview(mesh, resource->has_nodes ? &resource->nodes : nullptr);
        if (!plan) {
            return fail("the model has no drawable geometry with usable bounds");
        }
        for (const ModelPreviewDraw& part : plan->draws) {
            draws_.push_back(make_draw(mesh, part.first_index, part.index_count, part.model,
                                       scene_renderer::kInstanceFlagPreviewRig,
                                       plain_material_.material_index,
                                       plain_material_.bindless_texture_index));
        }
        return frame(plan->center, plan->radius, kPreviewDirection) ? Build::Ready
                                                                    : fail("cannot frame it");
    }
    }
    return Build::Failed;
}

void AssetPreview::prepare_frame() {
    job_.reset();
    // The policy picks the preview: none after a frame that could not be submitted (nothing would
    // draw it, the device frees no slot while it skips frames, and the loop does not wait), else
    // the pane first, then the oldest visible thumbnail; one render per frame.
    const std::optional<NextPreview> next = state_.next_preview();
    if (!next) {
        return; // a load under way goes on: scrolling back finds it
    }
    Job job;
    if (next->is_pane) {
        job = Job{.key = next->key,
                  .is_pane = true,
                  .target = &pane_target_,
                  .extent = kPaneSize,
                  .recorded = false};
    } else {
        job = Job{.key = next->key,
                  .is_pane = false,
                  .target = &thumbnails_[next->slot],
                  .extent = kThumbnailSize,
                  .recorded = false};
    }

    if (!ensure_target(*job.target, job.extent)) {
        mark_failed(job);
        return;
    }
    const Build built = build(job.key);
    if (built == Build::Failed) {
        let_go();
        mark_failed(job);
    }
    if (built != Build::Ready) {
        return;
    }

    scene_renderer::FrameInput input;
    input.camera = camera_;
    input.render_width = job.extent;
    input.render_height = job.extent;
    input.draws = draws_;
    input.materials = residency_.material_table().records();
    input.shadows_enabled = false;
    input.upload_lights = false;
    // A preview has no environment (ADR-0022 section 2), so a thumbnail does not depend on the open
    // scene and metals stay dark in it (they only reflect the environment).
    input.upload_environment = false;
    renderer_->begin_frame(input);
    if (renderer_->frame_stats().draws_submitted == 0) {
        // A mesh without an attribute stream draws nothing: a blank image would pass for a result.
        AURORE_LOG_WARN("Editor", "Cannot preview asset {}: nothing in it can be drawn",
                        job.key.id.to_string());
        let_go();
        mark_failed(job);
        return;
    }
    job_ = job;
}

void AssetPreview::record(rhi::CommandList& cmd, render_graph::TransientPool& transients) {
    if (!job_) {
        return;
    }
    Target& target = *job_->target;
    // The rig's pixels and the clear colour pass through the post pass unchanged (0036:T001).
    render_graph::RenderGraph graph(transients);
    const render_graph::GraphImageHandle color = graph.import_image(
        "preview color", {.image = target.image,
                          .initial_state = target.rendered ? rhi::ResourceState::ShaderReadOnly
                                                           : rhi::ResourceState::Undefined});
    renderer_->add_passes(graph, {.color = color, .clear_color = kPreviewClearColor});
    graph.compile();
    graph.execute(cmd);
    target.rendered = true;
    job_->recorded = true;
}

void AssetPreview::finish_frame(bool submitted) {
    if (job_ && job_->recorded && submitted) {
        state_.complete(NextPreview{.key = job_->key, .is_pane = job_->is_pane, .slot = 0});
        let_go(); // the frame that drew with it is recorded
    }
    job_.reset();
    state_.finish_frame(submitted);
    release_retired(false);
}

} // namespace aurore::editor
