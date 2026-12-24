#define GLM_ENABLE_EXPERIMENTAL
#include "inspector_panel.hpp"

#include <aurore/core/light_units.hpp>
#include <aurore/core/logging.hpp>
#include <aurore/core/utf8.hpp>
#include <aurore/ecs/name.hpp>
#include <aurore/rhi/descriptor.hpp>
#include <aurore/world/components.hpp>
#include <aurore/world/terrain.hpp>
#include <aurore/world/vegetation.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <glm/gtc/quaternion.hpp>
#include <glm/gtx/quaternion.hpp>
#include <imgui.h>
#include <optional>
#include <string>
#include <string_view>
#include <variant>

#include "camera_authoring.hpp"
#include "edit_history.hpp"
#include "entity_name.hpp"
#include "fog_authoring.hpp"
#include "kit/widgets.hpp"
#include "light_feed.hpp"
#include "material_authoring.hpp"
#include "physics_authoring.hpp"
#include "terrain_authoring.hpp"
#include "vegetation_authoring.hpp"

namespace aurore::editor {

namespace {

bool has_transform(const ecs::Registry& registry, ecs::Entity entity) {
    return registry.has<world::Transform>(entity);
}

// Position/scale are edited directly; rotation is edited as Euler
// degrees (glm::eulerAngles/glm::quat(glm::vec3) round-trip) - "more
// suitable for human editing" than raw quaternion components, mirrors
// ImGuizmo's own documented DecomposeMatrixToComponents/
// RecomposeMatrixFromComponents convention (research.md Question 2).
// The transform widget whose interaction is open in the history (kNoWidget: none). Only the
// widget that opened an interaction may end it, so a neighbour's deactivation in the same
// frame cannot close the interaction that was just opened.
constexpr int kNoWidget = -1;
int g_open_widget = kNoWidget;

// Called right after a transform widget is submitted. One interaction (activation to
// deactivation; a drag or a typed value) is one history entry; `before_widget` is the
// Transform as it was before the widget could change it this frame.
void track_transform_widget(ecs::Registry& registry, ecs::Entity entity, EditHistory& history,
                            int widget, const world::Transform& before_widget) {
    if (ImGui::IsItemActivated()) {
        history.begin_transform_edit(registry, entity, before_widget);
        g_open_widget = widget;
    }
    if (ImGui::IsItemDeactivated() && g_open_widget == widget) {
        history.end_transform_edit(registry);
        g_open_widget = kNoWidget;
    }
}

bool draw_transform_inspector(ecs::Registry& registry, ecs::Entity entity, EditHistory& history,
                              MaterialInspectorContext& /*materials*/) {
    world::Transform& transform = registry.get<world::Transform>(entity);
    bool changed = false;

    world::Transform before = transform;
    changed |= ImGui::DragFloat3("Position", &transform.position.x, 0.05F);
    track_transform_widget(registry, entity, history, 0, before);

    before = transform;
    glm::vec3 euler_degrees = glm::degrees(glm::eulerAngles(transform.rotation));
    if (ImGui::DragFloat3("Rotation", &euler_degrees.x, 1.0F)) {
        transform.rotation = glm::quat(glm::radians(euler_degrees));
        changed = true;
    }
    track_transform_widget(registry, entity, history, 1, before);

    before = transform;
    changed |= ImGui::DragFloat3("Scale", &transform.scale.x, 0.05F, 0.0001F);
    track_transform_widget(registry, entity, history, 2, before);

    return changed;
}

bool has_light(const ecs::Registry& registry, ecs::Entity entity) {
    return registry.has<world::Light>(entity);
}

// The Light widgets' ids in g_open_widget (the transform widgets use 0-2). Same rule as the
// transform widgets: one interaction (a drag or a typed value) is one history entry holding the
// Light as it was before the widget could change it this frame.
constexpr int kLightColorWidget = 10;
constexpr int kLightIntensityWidget = 11;
constexpr int kLightRangeWidget = 12;
constexpr int kLightShadowWidget = 13;
// 1000 times the version 1 maximum (the version 1 to 2 factor, ADR-0033 section 6).
constexpr float kMaxLightIntensity = 1000.0F * core::kRelativeIntensityScale;

void track_light_widget(ecs::Registry& registry, ecs::Entity entity, EditHistory& history,
                        int widget, const world::Light& before_widget) {
    if (ImGui::IsItemActivated()) {
        history.begin_light_edit(registry, entity, before_widget);
        g_open_widget = widget;
    }
    if (ImGui::IsItemDeactivated() && g_open_widget == widget) {
        history.end_light_edit(registry);
        g_open_widget = kNoWidget;
    }
}

bool draw_light_inspector(ecs::Registry& registry, ecs::Entity entity, EditHistory& history,
                          MaterialInspectorContext& /*materials*/) {
    world::Light& light = registry.get<world::Light>(entity);
    bool changed = false;

    // The type is fixed at creation (ADR-0020 section 7).
    ImGui::TextDisabled("Type: %s",
                        light.type == world::LightType::Point ? "Point" : "Directional");

    world::Light before = light;
    const bool color_edited = kit::color_edit("Color", light.color, kit::ColorNumbers::Hdr, true);
    if (color_edited) {
        clamp_light_values(light);
    }
    changed |= color_edited;
    track_light_widget(registry, entity, history, kLightColorWidget, before);
    // The swatch's picker popup edits the color through items the swatch widget does not
    // report as activated: open the interaction here so it is still one undo entry. It ends when
    // no item is active any more (draw_inspector_panel). A widget that is itself active or just
    // deactivated (a drag or typed value) was tracked above.
    if (color_edited && !history.light_edit_open() && !ImGui::IsItemActive() &&
        !ImGui::IsItemDeactivated()) {
        history.begin_light_edit(registry, entity, before);
        g_open_widget = kLightColorWidget;
    }

    before = light;
    // Physical units (ADR-0033 section 5): lux for a directional light, candela for a point light.
    // The values are large, so the drag speed follows the value.
    const bool intensity_edited = ImGui::DragFloat(
        light.type == world::LightType::Point ? "Intensity (cd)###LightIntensity"
                                              : "Intensity (lux)###LightIntensity",
        &light.intensity, std::max(1.0F, light.intensity * 0.005F), 0.0F, kMaxLightIntensity,
        "%.0f", ImGuiSliderFlags_AlwaysClamp | ImGuiSliderFlags_NoRoundToFormat);
    if (intensity_edited) {
        clamp_light_values(light);
    }
    changed |= intensity_edited;
    track_light_widget(registry, entity, history, kLightIntensityWidget, before);

    if (light.type == world::LightType::Point) {
        before = light;
        const bool range_edited =
            ImGui::DragFloat("Range", &light.range, 0.05F, kMinPointLightRange, 1000.0F, "%.2f m",
                             ImGuiSliderFlags_AlwaysClamp);
        if (range_edited) {
            clamp_light_values(light);
        }
        changed |= range_edited;
        track_light_widget(registry, entity, history, kLightRangeWidget, before);
    } else {
        before = light;
        changed |= ImGui::Checkbox("Cast Shadows", &light.cast_shadows);
        track_light_widget(registry, entity, history, kLightShadowWidget, before);
    }
    return changed;
}

bool has_material_target(const ecs::Registry& registry, ecs::Entity entity) {
    return registry.has<world::MeshRenderer>(entity);
}

// The Material widgets' ids in g_open_widget (transform 0-2, light 10-13). One interaction (a
// drag, a typed value or a colour picker session) is one history entry holding the material's
// values before the widget could change them this frame.
constexpr int kMaterialColorWidget = 20;
constexpr int kMaterialRoughnessWidget = 21;
constexpr int kMaterialMetallicWidget = 22;
constexpr int kMaterialNormalScaleWidget = 23;
constexpr int kMaterialOcclusionWidget = 24;
// The foliage values (0038:T001, ADR-0037 section 2).
constexpr int kMaterialAlphaMaskWidget = 25;
constexpr int kMaterialAlphaCutoffWidget = 26;
constexpr int kMaterialDoubleSidedWidget = 27;
constexpr int kMaterialTranslucencyWidget = 28;
constexpr float kMaxNormalScale = 4.0F;
constexpr float kNormalScaleSpeed = 0.01F;
constexpr ImVec4 kWarningColor{1.0F, 0.75F, 0.2F, 1.0F};
constexpr ImVec4 kErrorColor{1.0F, 0.35F, 0.3F, 1.0F};

// Called right after a material value widget is submitted. The edit is applied to the resident
// material immediately (live feedback) and one history entry spans activation to deactivation.
void finish_material_widget(MaterialInspectorContext& context, EditHistory& history,
                            const ecs::Registry& registry, const core::AssetId& material,
                            int widget, bool edited, bool picker_popup,
                            const assets::MaterialAsset& before,
                            const assets::MaterialAsset& values) {
    if (ImGui::IsItemActivated()) {
        history.begin_material_edit(registry, material, before);
        g_open_widget = widget;
    }
    // A colour swatch's picker popup edits through items the swatch does not report as
    // activated: open the interaction here so it is still one undo entry; it ends when no item
    // is active any more (draw_inspector_panel).
    if (edited && picker_popup && !history.material_edit_open() && !ImGui::IsItemActive() &&
        !ImGui::IsItemDeactivated()) {
        history.begin_material_edit(registry, material, before);
        g_open_widget = widget;
    }
    if (edited) {
        const AuthoringResult applied = apply_material_values(context.assets, material, values);
        if (!applied.ok) {
            context.report(false, applied.message);
        }
    }
    if (ImGui::IsItemDeactivated() && g_open_widget == widget) {
        history.end_material_edit();
        g_open_widget = kNoWidget;
    }
}

// The texture slot rows: the current texture, a catalog list and a "Browse..." request (the OS
// dialog runs in `main`, after the panels).
void draw_texture_slots(MaterialInspectorContext& context, EditHistory& history,
                        const core::AssetId& material,
                        const residency::ResidentMaterial& resident) {
    static constexpr std::array<const char*, assets::kTextureSlotCount> kSlotLabels = {
        "Base Color (sRGB)", "Normal (data)", "Roughness (data)", "Metallic (data)",
        "Occlusion (data)"};
    for (std::size_t i = 0; i < assets::kTextureSlotCount; ++i) {
        const auto slot = static_cast<assets::TextureSlot>(i);
        const core::AssetId texture = resident.asset.textures[i];
        std::string current = "(none)";
        if (!texture.is_null()) {
            current = asset_label(context.assets, texture);
            if (resident.texture_indices[i] == rhi::kInvalidBindlessIndex) {
                current += " (unresolved)";
            }
        }
        ImGui::PushID(static_cast<int>(i));
        ImGui::TextUnformatted(kSlotLabels[i]);
        ImGui::SetNextItemWidth(-90.0F);
        if (ImGui::BeginCombo("##texture", current.c_str())) {
            if (ImGui::Selectable("(none)", texture.is_null())) {
                const AuthoringResult result = set_material_texture(
                    context.assets, history, material, slot, core::AssetId::null());
                context.report(result.ok, result.message);
            }
            for (const assets::CatalogEntry& entry :
                 context.assets.database.catalog().entries_of_kind(assets::AssetKind::Texture)) {
                const std::string label = core::to_generic_utf8(entry.relative_path);
                if (ImGui::Selectable(label.c_str(), entry.id == texture)) {
                    const AuthoringResult result =
                        set_material_texture(context.assets, history, material, slot, entry.id);
                    context.report(result.ok, result.message);
                }
            }
            ImGui::EndCombo();
        }
        ImGui::SameLine();
        if (ImGui::Button("Browse...")) {
            context.texture_pick = TexturePickRequest{.material = material, .slot = slot};
        }
        ImGui::PopID();
    }
}

bool draw_material_inspector(ecs::Registry& registry, ecs::Entity entity, EditHistory& history,
                             MaterialInspectorContext& context) {
    editor::SceneAssets& manager = context.assets;
    const core::AssetId assigned = registry.has<world::MaterialRef>(entity)
                                       ? registry.get<world::MaterialRef>(entity).material
                                       : core::AssetId::null();
    const residency::ResidentMaterial* resident =
        assigned.is_null() ? nullptr : manager.find_material(assigned);

    std::string label = "(none)";
    if (!assigned.is_null()) {
        label = asset_label(manager, assigned) + (resident == nullptr ? " (unresolved)" : "");
    }
    bool changed = false;
    if (ImGui::BeginCombo("Asset##material", label.c_str())) {
        if (ImGui::Selectable("(none)", assigned.is_null())) {
            const AuthoringResult result =
                assign_material(manager, registry, history, entity, core::AssetId::null());
            context.report(result.ok, result.message);
            changed = true;
        }
        for (const assets::CatalogEntry& entry :
             manager.database.catalog().entries_of_kind(assets::AssetKind::Material)) {
            const std::string entry_label = core::to_generic_utf8(entry.relative_path);
            if (ImGui::Selectable(entry_label.c_str(), entry.id == assigned)) {
                const AuthoringResult result =
                    assign_material(manager, registry, history, entity, entry.id);
                context.report(result.ok, result.message);
                changed = true;
            }
        }
        ImGui::EndCombo();
    }

    // Material asset editing writes asset files outside the Play copy: disabled while playing.
    const bool asset_editing_refused = context.edit_refusal.has_value();
    if (asset_editing_refused) {
        ImGui::PushStyleColor(ImGuiCol_Text, kWarningColor);
        ImGui::TextWrapped("%s", context.edit_refusal->c_str());
        ImGui::PopStyleColor();
    }
    ImGui::BeginDisabled(asset_editing_refused);
    static std::array<char, 65> new_material_name{};
    ImGui::InputTextWithHint("##new_material_name", "New material name", new_material_name.data(),
                             new_material_name.size());
    ImGui::SameLine();
    if (ImGui::Button("New Material")) {
        const AuthoringResult result = create_and_assign_material(
            manager, registry, history, entity, std::string_view(new_material_name.data()));
        context.report(result.ok, result.message);
        if (result.ok) {
            new_material_name.fill('\0');
        }
        changed = true;
    }

    if (!assigned.is_null() && resident == nullptr) {
        ImGui::PushStyleColor(ImGuiCol_Text, kWarningColor);
        ImGui::TextWrapped("Unresolved reference %s: drawn with the error material; the "
                           "reference is kept and saved.",
                           assigned.to_string().c_str());
        ImGui::PopStyleColor();
    }

    if (resident != nullptr) {
        if (resident->dirty) {
            ImGui::PushStyleColor(ImGuiCol_Text, kWarningColor);
            ImGui::TextUnformatted("* unsaved changes (File > Save writes the material file)");
            ImGui::PopStyleColor();
        }
        const assets::MaterialAsset before = resident->asset;
        assets::MaterialAsset values = before;

        bool edited = kit::color_edit("Base Color Factor", values.base_color_factor,
                                      kit::ColorNumbers::Bytes, true);
        finish_material_widget(context, history, registry, assigned, kMaterialColorWidget, edited,
                               true, before, values);
        changed |= edited;

        edited = ImGui::SliderFloat("Roughness", &values.roughness_factor, 0.0F, 1.0F, "%.3f",
                                    ImGuiSliderFlags_AlwaysClamp);
        finish_material_widget(context, history, registry, assigned, kMaterialRoughnessWidget,
                               edited, false, before, values);
        changed |= edited;

        edited = ImGui::SliderFloat("Metallic", &values.metallic_factor, 0.0F, 1.0F, "%.3f",
                                    ImGuiSliderFlags_AlwaysClamp);
        finish_material_widget(context, history, registry, assigned, kMaterialMetallicWidget,
                               edited, false, before, values);
        changed |= edited;

        edited = ImGui::DragFloat("Normal Scale", &values.normal_scale, kNormalScaleSpeed, 0.0F,
                                  kMaxNormalScale, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        finish_material_widget(context, history, registry, assigned, kMaterialNormalScaleWidget,
                               edited, false, before, values);
        changed |= edited;

        edited = ImGui::SliderFloat("Occlusion Strength", &values.occlusion_strength, 0.0F, 1.0F,
                                    "%.3f", ImGuiSliderFlags_AlwaysClamp);
        finish_material_widget(context, history, registry, assigned, kMaterialOcclusionWidget,
                               edited, false, before, values);
        changed |= edited;

        // Foliage (ADR-0037 section 2): a cut-out alpha mask, both faces drawn, sun transmission.
        bool masked = values.alpha_mode == assets::AlphaMode::Mask;
        edited = ImGui::Checkbox("Alpha Mask", &masked);
        values.alpha_mode = masked ? assets::AlphaMode::Mask : assets::AlphaMode::Opaque;
        finish_material_widget(context, history, registry, assigned, kMaterialAlphaMaskWidget,
                               edited, false, before, values);
        changed |= edited;

        ImGui::BeginDisabled(values.alpha_mode != assets::AlphaMode::Mask);
        edited = ImGui::SliderFloat("Alpha Cutoff", &values.alpha_cutoff, 0.0F, 1.0F, "%.3f",
                                    ImGuiSliderFlags_AlwaysClamp);
        finish_material_widget(context, history, registry, assigned, kMaterialAlphaCutoffWidget,
                               edited, false, before, values);
        changed |= edited;
        ImGui::EndDisabled();

        edited = ImGui::Checkbox("Double Sided", &values.double_sided);
        finish_material_widget(context, history, registry, assigned, kMaterialDoubleSidedWidget,
                               edited, false, before, values);
        changed |= edited;

        edited = ImGui::SliderFloat("Translucency", &values.translucency, 0.0F, 1.0F, "%.3f",
                                    ImGuiSliderFlags_AlwaysClamp);
        finish_material_widget(context, history, registry, assigned, kMaterialTranslucencyWidget,
                               edited, false, before, values);
        changed |= edited;

        ImGui::Separator();
        draw_texture_slots(context, history, assigned, *resident);
    }
    ImGui::EndDisabled();

    if (!context.status.empty()) {
        ImGui::PushStyleColor(ImGuiCol_Text, context.status_ok
                                                 ? ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled)
                                                 : kErrorColor);
        ImGui::TextWrapped("%s", context.status.c_str());
        ImGui::PopStyleColor();
    }
    return changed;
}

bool has_rigid_body(const ecs::Registry& registry, ecs::Entity entity) {
    return registry.has<world::RigidBody>(entity);
}

bool has_collider(const ecs::Registry& registry, ecs::Entity entity) {
    return registry.has<world::Collider>(entity);
}

bool has_character_controller(const ecs::Registry& registry, ecs::Entity entity) {
    return registry.has<world::CharacterController>(entity);
}

bool has_camera(const ecs::Registry& registry, ecs::Entity entity) {
    return registry.has<world::Camera>(entity);
}

bool has_terrain_component(const ecs::Registry& registry, ecs::Entity entity) {
    return registry.has<world::Terrain>(entity);
}

bool has_vegetation_component(const ecs::Registry& registry, ecs::Entity entity) {
    return registry.has<world::Vegetation>(entity);
}

// The physics widgets' ids in g_open_widget (transform 0-2, light 10-13, material 20-24). One
// interaction (a drag or a typed value) is one PhysicsEdit holding the RigidBody, Collider and
// CharacterController as they were before the widget could change them this frame (ADR-0025
// section 7, ADR-0028 section 4).
constexpr int kMassWidget = 30;
constexpr int kFrictionWidget = 31;
constexpr int kRestitutionWidget = 32;
constexpr int kCenterWidget = 33;
constexpr int kHalfExtentsWidget = 34;
constexpr int kRadiusWidget = 35;
constexpr int kCharacterRadiusWidget = 36;
constexpr int kCharacterHeightWidget = 37;
constexpr int kCharacterWalkSpeedWidget = 38;
constexpr int kCharacterJumpHeightWidget = 39;
constexpr int kCharacterSlopeWidget = 40;
constexpr int kCharacterStepHeightWidget = 41;
// The camera's widgets (ADR-0029 section 1) use the same PhysicsEdit interactions.
constexpr int kCameraFovWidget = 42;
constexpr int kCameraNearWidget = 43;
constexpr int kCameraFarWidget = 44;
constexpr int kCameraDistanceWidget = 45;
constexpr int kCameraPivotHeightWidget = 46;
constexpr int kCameraMinPitchWidget = 47;
constexpr int kCameraMaxPitchWidget = 48;
constexpr int kCameraSensitivityWidget = 49;
constexpr int kCameraFollowDampingWidget = 50;
constexpr int kCameraCollisionRadiusWidget = 51;
constexpr float kPhysicsDragSpeed = 0.01F;

void track_physics_widget(const ecs::Registry& registry, ecs::Entity entity, EditHistory& history,
                          int widget, const PhysicsState& before_widget) {
    if (ImGui::IsItemActivated()) {
        history.begin_physics_edit(registry, entity, before_widget);
        g_open_widget = widget;
    }
    if (ImGui::IsItemDeactivated() && g_open_widget == widget) {
        history.end_physics_edit(registry);
        g_open_widget = kNoWidget;
    }
}

// The eligibility rule of ADR-0013/0025, explained when the entity does not become a body.
void draw_physics_status(const ecs::Registry& registry, ecs::Entity entity) {
    if (const std::optional<std::string_view> message = physics_status_message(registry, entity)) {
        ImGui::PushStyleColor(ImGuiCol_Text, kWarningColor);
        ImGui::TextWrapped("%.*s", static_cast<int>(message->size()), message->data());
        ImGui::PopStyleColor();
    }
}

bool draw_rigid_body_inspector(ecs::Registry& registry, ecs::Entity entity, EditHistory& history,
                               MaterialInspectorContext& /*materials*/) {
    draw_physics_status(registry, entity);
    bool changed = false;

    static constexpr std::array<const char*, 3> kMotionLabels = {"Static", "Kinematic", "Dynamic"};
    static constexpr std::array<physics::MotionType, 3> kMotionTypes = {
        physics::MotionType::Static, physics::MotionType::Kinematic, physics::MotionType::Dynamic};
    const physics::MotionType current = registry.get<world::RigidBody>(entity).motion_type;
    const char* current_label = kMotionLabels[0];
    for (std::size_t i = 0; i < kMotionTypes.size(); ++i) {
        if (kMotionTypes[i] == current) {
            current_label = kMotionLabels[i];
        }
    }
    if (ImGui::BeginCombo("Motion", current_label)) {
        for (std::size_t i = 0; i < kMotionTypes.size(); ++i) {
            if (ImGui::Selectable(kMotionLabels[i], kMotionTypes[i] == current)) {
                changed |= set_motion_type(registry, history, entity, kMotionTypes[i]);
            }
        }
        ImGui::EndCombo();
    }

    world::RigidBody& body = registry.get<world::RigidBody>(entity);
    const auto value_widget = [&](const char* label, float* value, float low, float high,
                                  const char* format, ImGuiSliderFlags extra, int widget) {
        const PhysicsState before = capture_physics(registry, entity);
        const bool edited = ImGui::DragFloat(label, value, kPhysicsDragSpeed, low, high, format,
                                             ImGuiSliderFlags_AlwaysClamp | extra);
        if (edited) {
            clamp_rigid_body(body);
        }
        track_physics_widget(registry, entity, history, widget, before);
        changed |= edited;
    };
    value_widget("Mass (kg)", &body.mass, kMinMass, kMaxMass, "%.3f", ImGuiSliderFlags_Logarithmic,
                 kMassWidget);
    value_widget("Friction", &body.friction, 0.0F, kMaxFriction, "%.3f", ImGuiSliderFlags_None,
                 kFrictionWidget);
    value_widget("Restitution", &body.restitution, 0.0F, kMaxRestitution, "%.3f",
                 ImGuiSliderFlags_None, kRestitutionWidget);

    if (ImGui::Button("Remove Rigid Body")) {
        changed |= remove_rigid_body(registry, history, entity);
    }
    return changed;
}

bool draw_collider_inspector(ecs::Registry& registry, ecs::Entity entity, EditHistory& history,
                             MaterialInspectorContext& context) {
    draw_physics_status(registry, entity);
    bool changed = false;

    const ColliderShapeKind kind = collider_shape_kind(registry.get<world::Collider>(entity));
    if (ImGui::BeginCombo("Shape", kind == ColliderShapeKind::Box ? "Box" : "Sphere")) {
        if (ImGui::Selectable("Box", kind == ColliderShapeKind::Box)) {
            changed |= set_collider_shape(registry, history, entity, ColliderShapeKind::Box);
        }
        if (ImGui::Selectable("Sphere", kind == ColliderShapeKind::Sphere)) {
            changed |= set_collider_shape(registry, history, entity, ColliderShapeKind::Sphere);
        }
        ImGui::EndCombo();
    }

    // Fetched after the shape selector, which may have replaced the shape alternative.
    world::Collider& collider = registry.get<world::Collider>(entity);
    PhysicsState before = capture_physics(registry, entity);
    bool edited =
        ImGui::DragFloat3("Center (m)", &collider.center.x, kPhysicsDragSpeed, -kMaxColliderCenter,
                          kMaxColliderCenter, "%.3f", ImGuiSliderFlags_AlwaysClamp);
    if (edited) {
        clamp_collider(collider);
    }
    track_physics_widget(registry, entity, history, kCenterWidget, before);
    changed |= edited;

    before = capture_physics(registry, entity);
    if (auto* box = std::get_if<physics::BoxShape>(&collider.shape)) {
        edited = ImGui::DragFloat3("Half Extents (m)", &box->half_extents.x, kPhysicsDragSpeed,
                                   kMinColliderSize, kMaxColliderSize, "%.3f",
                                   ImGuiSliderFlags_AlwaysClamp);
        if (edited) {
            clamp_collider(collider);
        }
        track_physics_widget(registry, entity, history, kHalfExtentsWidget, before);
    } else if (auto* sphere = std::get_if<physics::SphereShape>(&collider.shape)) {
        edited =
            ImGui::DragFloat("Radius (m)", &sphere->radius, kPhysicsDragSpeed, kMinColliderSize,
                             kMaxColliderSize, "%.3f", ImGuiSliderFlags_AlwaysClamp);
        if (edited) {
            clamp_collider(collider);
        }
        track_physics_widget(registry, entity, history, kRadiusWidget, before);
    }
    changed |= edited;

    if (registry.has<world::MeshRenderer>(entity)) {
        if (ImGui::Button("Fit to Mesh")) {
            changed |= fit_collider_to_mesh(registry, context.assets, history, entity);
        }
        ImGui::SameLine();
    }
    if (ImGui::Button("Remove Collider")) {
        changed |= remove_collider(registry, history, entity);
    }
    return changed;
}

// The character (ADR-0028 section 4): why Play does not use it, its six values with clamped
// widgets (one interaction is one PhysicsEdit, as for the collider) and its removal.
bool draw_character_controller_inspector(ecs::Registry& registry, ecs::Entity entity,
                                         EditHistory& history,
                                         MaterialInspectorContext& /*materials*/) {
    if (const std::optional<std::string> message = character_status_message(registry, entity)) {
        ImGui::PushStyleColor(ImGuiCol_Text, kWarningColor);
        ImGui::TextWrapped("%s", message->c_str());
        ImGui::PopStyleColor();
    }
    bool changed = false;
    world::CharacterController& controller = registry.get<world::CharacterController>(entity);
    const auto value_widget = [&](const char* label, float* value, float low, float high,
                                  const char* format, int widget) {
        const PhysicsState before = capture_physics(registry, entity);
        const bool edited = ImGui::DragFloat(label, value, kPhysicsDragSpeed, low, high, format,
                                             ImGuiSliderFlags_AlwaysClamp);
        if (edited) {
            clamp_character(controller);
        }
        track_physics_widget(registry, entity, history, widget, before);
        changed |= edited;
    };
    value_widget("Radius (m)", &controller.radius, kMinCharacterRadius, kMaxCharacterRadius, "%.3f",
                 kCharacterRadiusWidget);
    value_widget("Height (m)", &controller.height, 2.0F * controller.radius, kMaxCharacterHeight,
                 "%.3f", kCharacterHeightWidget);
    value_widget("Walk Speed (m/s)", &controller.walk_speed, 0.0F, world::kMaxCharacterWalkSpeed,
                 "%.2f", kCharacterWalkSpeedWidget);
    value_widget("Jump Height (m)", &controller.jump_height, 0.0F, kMaxCharacterJumpHeight, "%.3f",
                 kCharacterJumpHeightWidget);
    value_widget("Max Slope (deg)", &controller.max_slope_degrees, kMinCharacterSlopeDegrees,
                 kMaxCharacterSlopeDegrees, "%.1f", kCharacterSlopeWidget);
    value_widget("Step Height (m)", &controller.step_height, 0.0F, kMaxCharacterStepHeight, "%.3f",
                 kCharacterStepHeightWidget);

    if (ImGui::Button("Remove Character Controller")) {
        changed |= remove_character_controller(registry, history, entity);
    }
    return changed;
}

// The Play camera (ADR-0029 section 1): why Play does not use it, its ten values with clamped
// widgets (one interaction is one PhysicsEdit, as for the character) and its removal. The bounds
// that depend on another value (far, the pitch limits) follow it, as the character's height
// follows its radius.
bool draw_camera_inspector(ecs::Registry& registry, ecs::Entity entity, EditHistory& history,
                           MaterialInspectorContext& /*materials*/) {
    if (const std::optional<std::string> message = camera_status_message(registry, entity)) {
        ImGui::PushStyleColor(ImGuiCol_Text, kWarningColor);
        ImGui::TextWrapped("%s", message->c_str());
        ImGui::PopStyleColor();
    }
    ImGui::TextDisabled("Play follows the character with it; its Transform is not used.");
    bool changed = false;
    world::Camera& camera = registry.get<world::Camera>(entity);
    const auto value_widget = [&](const char* label, float* value, float speed, float low,
                                  float high, const char* format, int widget) {
        const PhysicsState before = capture_physics(registry, entity);
        const bool edited =
            ImGui::DragFloat(label, value, speed, low, high, format, ImGuiSliderFlags_AlwaysClamp);
        if (edited) {
            clamp_camera(camera);
        }
        track_physics_widget(registry, entity, history, widget, before);
        changed |= edited;
    };
    value_widget("Field of View (deg)", &camera.fov_degrees, 0.1F, world::kMinCameraFovDegrees,
                 world::kMaxCameraFovDegrees, "%.1f", kCameraFovWidget);
    value_widget("Near (m)", &camera.near_plane, 0.001F, kMinCameraNearPlane, kMaxCameraNearPlane,
                 "%.3f", kCameraNearWidget);
    value_widget("Far (m)", &camera.far_plane, 0.5F, camera.near_plane + kMinCameraPlaneGap,
                 kMaxCameraFarPlane, "%.1f", kCameraFarWidget);
    value_widget("Distance (m)", &camera.distance, kPhysicsDragSpeed, world::kMinCameraDistance,
                 world::kMaxCameraDistance, "%.2f", kCameraDistanceWidget);
    value_widget("Pivot Height (m)", &camera.pivot_height, kPhysicsDragSpeed, 0.0F,
                 world::kMaxCameraPivotHeight, "%.2f", kCameraPivotHeightWidget);
    value_widget("Min Pitch (deg)", &camera.min_pitch_degrees, 0.1F, -world::kMaxCameraPitchDegrees,
                 camera.max_pitch_degrees - kMinCameraPitchGapDegrees, "%.1f",
                 kCameraMinPitchWidget);
    value_widget("Max Pitch (deg)", &camera.max_pitch_degrees, 0.1F,
                 camera.min_pitch_degrees + kMinCameraPitchGapDegrees,
                 world::kMaxCameraPitchDegrees, "%.1f", kCameraMaxPitchWidget);
    value_widget("Sensitivity (rad/count)", &camera.sensitivity, 0.0001F, kMinCameraSensitivity,
                 world::kMaxCameraSensitivity, "%.4f", kCameraSensitivityWidget);
    value_widget("Follow Damping (s)", &camera.follow_damping, kPhysicsDragSpeed, 0.0F,
                 world::kMaxCameraFollowDamping, "%.2f", kCameraFollowDampingWidget);
    value_widget("Collision Radius (m)", &camera.collision_radius, 0.001F,
                 kMinCameraCollisionRadius, world::kMaxCameraCollisionRadius, "%.3f",
                 kCameraCollisionRadiusWidget);

    if (ImGui::Button("Remove Camera")) {
        changed |= remove_camera(registry, history, entity);
    }
    return changed;
}

// The terrain's widgets (ADR-0035 section 4, 0037:T003) use ids 60-99. One value interaction is
// one settings entry; each action (size, Regenerate, Import, Apply Rules, a layer map, Remove) is
// one entry of its own.
constexpr int kTerrainSpacingWidget = 60;
constexpr int kTerrainHeightScaleWidget = 61;
constexpr int kTerrainSeedWidget = 62;
constexpr int kTerrainOctavesWidget = 63;
constexpr int kTerrainWavelengthWidget = 64;
constexpr int kTerrainPersistenceWidget = 65;
constexpr int kTerrainLacunarityWidget = 66;
constexpr int kTerrainRockSlopeMinWidget = 67;
constexpr int kTerrainRockSlopeMaxWidget = 68;
constexpr int kTerrainGrassSlopeMinWidget = 69;
constexpr int kTerrainGrassSlopeMaxWidget = 70;
constexpr int kTerrainGrassHeightMinWidget = 71;
constexpr int kTerrainGrassHeightMaxWidget = 72;
constexpr int kTerrainLayerWidgetBase = 80; // + 2 * layer: tiling, + 1: contrast
constexpr std::array<const char*, world::kTerrainLayerCount> kTerrainLayerNames = {"Dirt", "Grass",
                                                                                   "Rock", "Spare"};
constexpr std::array<TerrainLayerMap, 4> kTerrainMaps = {
    TerrainLayerMap::BaseColor, TerrainLayerMap::Normal, TerrainLayerMap::Roughness,
    TerrainLayerMap::Height};
constexpr std::array<const char*, 4> kTerrainMapNames = {"Base Color", "Normal", "Roughness",
                                                         "Height"};

void log_terrain_result(const TerrainAuthoringResult& result) {
    if (result.ok) {
        AURORE_LOG_INFO("Editor", "Terrain: {}", result.message);
    } else {
        AURORE_LOG_WARN("Editor", "Terrain: {}", result.message);
    }
}

// A height scale or spacing change moves the surface: the plants follow it on the same entry
// (0038:T004).
void track_terrain_widget(ecs::Registry& registry, ecs::Entity entity, EditHistory& history,
                          int widget, const world::Terrain& before_widget) {
    if (ImGui::IsItemActivated()) {
        history.begin_terrain_edit(registry, entity, before_widget);
        g_open_widget = widget;
    }
    if (ImGui::IsItemDeactivated() && g_open_widget == widget) {
        const std::uint64_t pushes = history.pushes();
        history.end_terrain_edit(registry);
        static_cast<void>(resnap_plants(registry, history, pushes));
        g_open_widget = kNoWidget;
    }
}

// The terrain's action chosen this frame, run after its widgets so no widget holds a reference to
// a replaced component.
struct TerrainActionRequest {
    enum class Kind : std::uint8_t { None, Resize, Regenerate, ApplyRules, ClearMap, Remove };
    Kind kind = Kind::None;
    std::uint32_t sample_count = 0;
    std::uint32_t layer = 0;
    TerrainLayerMap map = TerrainLayerMap::BaseColor;
};

// The terrain (ADR-0035 sections 4 and 5): why it is not drawn, its size and spacing, the
// generator with Regenerate and Import Height Map, the slope and height rules with Apply Rules, the
// four layers (maps, tiling, contrast, triplanar) and its removal. The data actions are disabled
// with the Play refusal while playing (Play never changes terrain data).
bool draw_terrain_inspector(ecs::Registry& registry, ecs::Entity entity, EditHistory& history,
                            MaterialInspectorContext& context) {
    if (const std::optional<std::string> message = terrain_status_message(registry, entity)) {
        ImGui::PushStyleColor(ImGuiCol_Text, kWarningColor);
        ImGui::TextWrapped("%s", message->c_str());
        ImGui::PopStyleColor();
    }
    const bool data_locked = context.terrain_refusal.has_value();
    bool changed = false;
    TerrainActionRequest action;
    world::Terrain& terrain = registry.get<world::Terrain>(entity);

    const auto float_widget = [&](const char* label, float* value, float speed, float low,
                                  float high, const char* format, int widget) {
        const world::Terrain before = terrain_settings(terrain);
        const bool edited =
            ImGui::DragFloat(label, value, speed, low, high, format, ImGuiSliderFlags_AlwaysClamp);
        if (edited) {
            clamp_terrain_settings(terrain);
        }
        track_terrain_widget(registry, entity, history, widget, before);
        changed |= edited;
    };

    ImGui::Text("%u x %u samples, %.1f m wide", terrain.sample_count, terrain.sample_count,
                static_cast<double>(world::terrain_extent(terrain)));
    ImGui::BeginDisabled(data_locked);
    const std::string current_count = std::to_string(terrain.sample_count);
    if (ImGui::BeginCombo("Samples", current_count.c_str())) {
        for (const std::uint32_t count : kAuthoredTerrainSampleCounts) {
            const std::string label = std::to_string(count);
            if (ImGui::Selectable(label.c_str(), count == terrain.sample_count)) {
                action = {.kind = TerrainActionRequest::Kind::Resize, .sample_count = count};
            }
        }
        ImGui::EndCombo();
    }
    ImGui::EndDisabled();
    float_widget("Spacing (m)", &terrain.spacing, 0.01F, world::kMinTerrainSpacing,
                 world::kMaxTerrainSpacing, "%.2f", kTerrainSpacingWidget);
    float_widget("Height Scale (m)", &terrain.height_scale, 0.1F, kMinAuthoredTerrainHeightScale,
                 world::kMaxTerrainHeightScale, "%.1f", kTerrainHeightScaleWidget);

    // The tool mode and its brush (0037:T003a, Paint 0037:T003b): editor state, not scene data, so
    // not undoable.
    if (context.terrain_tool != nullptr &&
        ImGui::TreeNodeEx("Sculpt and Paint", ImGuiTreeNodeFlags_DefaultOpen)) {
        TerrainToolState& tool = *context.terrain_tool;
        ImGui::Checkbox("Brush Tool", &tool.active);
        int brush = static_cast<int>(tool.settings.brush);
        for (std::size_t i = 0; i < kSculptBrushNames.size(); ++i) {
            if (i > 0) {
                ImGui::SameLine();
            }
            ImGui::RadioButton(kSculptBrushNames[i], &brush, static_cast<int>(i));
        }
        tool.settings.brush = static_cast<SculptBrush>(brush);
        if (tool.settings.brush == SculptBrush::Paint) {
            int layer = static_cast<int>(tool.settings.layer);
            for (std::size_t i = 0; i < kTerrainLayerNames.size(); ++i) {
                if (i > 0) {
                    ImGui::SameLine();
                }
                const std::string label = std::string(kTerrainLayerNames[i]) + "##paint_layer";
                ImGui::RadioButton(label.c_str(), &layer, static_cast<int>(i));
            }
            tool.settings.layer = static_cast<std::uint32_t>(layer);
        }
        ImGui::DragFloat("Brush Radius (m)", &tool.settings.radius, 0.1F, kMinSculptRadius,
                         kMaxSculptRadius, "%.1f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SliderFloat("Brush Strength", &tool.settings.strength, kMinSculptStrength,
                           kMaxSculptStrength, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SliderFloat("Brush Falloff", &tool.settings.falloff, 0.0F, 1.0F, "%.2f",
                           ImGuiSliderFlags_AlwaysClamp);
        tool.settings = clamp_sculpt_settings(tool.settings);
        ImGui::TextDisabled("With the tool on, left-drag in a view sculpts or paints the chosen "
                            "layer (one undo step per stroke) instead of selecting.");
        ImGui::TreePop();
    }
    if (ImGui::TreeNodeEx("Generator", ImGuiTreeNodeFlags_DefaultOpen)) {
        world::TerrainGenerator& generator = terrain.generator;
        {
            const world::Terrain before = terrain_settings(terrain);
            changed |= ImGui::InputScalar("Seed", ImGuiDataType_U32, &generator.seed);
            track_terrain_widget(registry, entity, history, kTerrainSeedWidget, before);
        }
        {
            const world::Terrain before = terrain_settings(terrain);
            const std::uint32_t min_octaves = 1;
            const std::uint32_t max_octaves = world::kMaxTerrainOctaves;
            const bool edited =
                ImGui::SliderScalar("Octaves", ImGuiDataType_U32, &generator.octaves, &min_octaves,
                                    &max_octaves, "%u", ImGuiSliderFlags_AlwaysClamp);
            if (edited) {
                clamp_terrain_settings(terrain);
            }
            track_terrain_widget(registry, entity, history, kTerrainOctavesWidget, before);
            changed |= edited;
        }
        float_widget("Wavelength (m)", &generator.wavelength_meters, 1.0F,
                     kMinAuthoredTerrainWavelength, kMaxAuthoredTerrainWavelength, "%.0f",
                     kTerrainWavelengthWidget);
        float_widget("Persistence", &generator.persistence, 0.005F, kMinAuthoredTerrainPersistence,
                     kMaxAuthoredTerrainPersistence, "%.3f", kTerrainPersistenceWidget);
        float_widget("Lacunarity", &generator.lacunarity, 0.01F, kMinAuthoredTerrainLacunarity,
                     kMaxAuthoredTerrainLacunarity, "%.2f", kTerrainLacunarityWidget);
        ImGui::BeginDisabled(data_locked);
        if (ImGui::Button("Regenerate")) {
            action = {.kind = TerrainActionRequest::Kind::Regenerate};
        }
        ImGui::SameLine();
        if (ImGui::Button("Import Height Map...")) {
            context.terrain_pick = TerrainPickRequest{.entity = entity, .height_map = true};
        }
        ImGui::EndDisabled();
        ImGui::TextDisabled("Regenerate and Import replace the heights and the weights.");
        ImGui::TreePop();
    }

    if (ImGui::TreeNodeEx("Layer Rules", ImGuiTreeNodeFlags_DefaultOpen)) {
        world::TerrainRules& rules = terrain.rules;
        float_widget("Rock Slope Min (deg)", &rules.rock_slope_min_degrees, 0.1F, 0.0F,
                     90.0F - kMinTerrainSlopeGapDegrees, "%.1f", kTerrainRockSlopeMinWidget);
        float_widget("Rock Slope Max (deg)", &rules.rock_slope_max_degrees, 0.1F,
                     rules.rock_slope_min_degrees + kMinTerrainSlopeGapDegrees, 90.0F, "%.1f",
                     kTerrainRockSlopeMaxWidget);
        float_widget("Grass Slope Min (deg)", &rules.grass_slope_min_degrees, 0.1F, 0.0F,
                     90.0F - kMinTerrainSlopeGapDegrees, "%.1f", kTerrainGrassSlopeMinWidget);
        float_widget("Grass Slope Max (deg)", &rules.grass_slope_max_degrees, 0.1F,
                     rules.grass_slope_min_degrees + kMinTerrainSlopeGapDegrees, 90.0F, "%.1f",
                     kTerrainGrassSlopeMaxWidget);
        float_widget("Grass Height Min", &rules.grass_height_min, 0.002F, 0.0F,
                     1.0F - kMinTerrainHeightGap, "%.3f", kTerrainGrassHeightMinWidget);
        float_widget("Grass Height Max", &rules.grass_height_max, 0.002F,
                     rules.grass_height_min + kMinTerrainHeightGap, 1.0F, "%.3f",
                     kTerrainGrassHeightMaxWidget);
        ImGui::BeginDisabled(data_locked);
        if (ImGui::Button("Apply Rules")) {
            action = {.kind = TerrainActionRequest::Kind::ApplyRules};
        }
        ImGui::EndDisabled();
        ImGui::TextDisabled("Apply Rules refills the layer weights from these rules.");
        ImGui::TreePop();
    }

    for (std::uint32_t layer_index = 0; layer_index < world::kTerrainLayerCount; ++layer_index) {
        ImGui::PushID(static_cast<int>(layer_index));
        if (ImGui::TreeNode(kTerrainLayerNames.at(layer_index))) {
            world::TerrainLayer& layer = terrain.layers.at(layer_index);
            for (std::size_t map_index = 0; map_index < kTerrainMaps.size(); ++map_index) {
                const TerrainLayerMap map = kTerrainMaps.at(map_index);
                const core::AssetId& texture = terrain_layer_map(layer, map);
                ImGui::PushID(static_cast<int>(map_index));
                const std::string label =
                    texture.is_null() ? std::string("None") : asset_label(context.assets, texture);
                ImGui::Text("%s: %s", kTerrainMapNames.at(map_index), label.c_str());
                ImGui::BeginDisabled(data_locked);
                if (ImGui::SmallButton("Choose...")) {
                    context.terrain_pick = TerrainPickRequest{
                        .entity = entity, .height_map = false, .layer = layer_index, .map = map};
                }
                ImGui::EndDisabled();
                if (!texture.is_null()) {
                    ImGui::SameLine();
                    if (ImGui::SmallButton("Clear")) {
                        action = {.kind = TerrainActionRequest::Kind::ClearMap,
                                  .layer = layer_index,
                                  .map = map};
                    }
                }
                ImGui::PopID();
            }
            const int widget_base = kTerrainLayerWidgetBase + (2 * static_cast<int>(layer_index));
            float_widget("Tiling (m)", &layer.tiling_meters, 0.05F, kMinAuthoredTerrainTiling,
                         kMaxAuthoredTerrainTiling, "%.2f", widget_base);
            float_widget("Blend Contrast", &layer.blend_contrast, 0.005F, 0.0F, 1.0F, "%.3f",
                         widget_base + 1);
            const world::Terrain before = terrain_settings(terrain);
            if (ImGui::Checkbox("Triplanar", &layer.triplanar)) {
                history.record_terrain_settings(entity, before, terrain);
                changed = true;
            }
            ImGui::TreePop();
        }
        ImGui::PopID();
    }

    ImGui::BeginDisabled(data_locked);
    if (ImGui::Button("Remove Terrain")) {
        action = {.kind = TerrainActionRequest::Kind::Remove};
    }
    ImGui::EndDisabled();
    if (data_locked) {
        ImGui::TextDisabled("%s", context.terrain_refusal->c_str());
    }

    // `terrain` is not used below: an action may replace or remove the component.
    std::optional<TerrainAuthoringResult> result;
    const std::uint64_t pushes = history.pushes();
    switch (action.kind) {
    case TerrainActionRequest::Kind::Resize:
        result = set_terrain_sample_count(registry, history, entity, action.sample_count);
        break;
    case TerrainActionRequest::Kind::Regenerate:
        result = regenerate_terrain(registry, history, entity);
        break;
    case TerrainActionRequest::Kind::ApplyRules:
        result = apply_terrain_rules_action(registry, history, entity);
        break;
    case TerrainActionRequest::Kind::ClearMap:
        result = set_terrain_layer_texture(registry, history, entity, action.layer, action.map,
                                           core::AssetId::null());
        break;
    case TerrainActionRequest::Kind::Remove:
        result = remove_terrain(registry, history, entity);
        break;
    case TerrainActionRequest::Kind::None:
        break;
    }
    if (result.has_value()) {
        log_terrain_result(*result);
        context.report_terrain(result->ok, result->message);
        changed |= result->ok;
        // Regenerate and a new size move the surface; the plants follow on the same entry.
        if (result->ok) {
            static_cast<void>(resnap_plants(registry, history, pushes));
        }
    }
    if (!context.terrain_status.empty() && registry.has<world::Terrain>(entity)) {
        ImGui::PushStyleColor(ImGuiCol_Text, context.terrain_status_ok
                                                 ? ImGui::GetStyleColorVec4(ImGuiCol_Text)
                                                 : kWarningColor);
        ImGui::TextWrapped("%s", context.terrain_status.c_str());
        ImGui::PopStyleColor();
    }
    return changed;
}

// The vegetation's widgets (ADR-0037 sections 4, 5 and 7, 0038:T004) use ids 100-119 for the grass
// and 200 + 32 x type + field for the plant types. One value interaction is one settings entry;
// each action (add or remove a type, scatter, remove) is one entry of its own.
constexpr int kGrassDensityWidgetBase = 100; // + layer
constexpr int kGrassHeightMinWidget = 104;
constexpr int kGrassHeightMaxWidget = 105;
constexpr int kGrassWidthMinWidget = 106;
constexpr int kGrassWidthMaxWidget = 107;
constexpr int kGrassColorVariationWidget = 108;
constexpr int kGrassDrawDistanceWidget = 109;
constexpr int kPlantTypeWidgetBase = 200;
constexpr int kPlantTypeWidgetStride = 32;
enum PlantTypeWidget : std::uint8_t {
    kPlantDrawDistance,
    kPlantStiffness,
    kPlantTrunkSize,
    kPlantTrunkCenter,
    kPlantDensityBase, // + layer (4)
    kPlantSlopeMin = kPlantDensityBase + world::kTerrainLayerCount,
    kPlantSlopeMax,
    kPlantHeightMin,
    kPlantHeightMax,
    kPlantScaleMin,
    kPlantScaleMax,
    kPlantSpacing,
    kPlantSeed,
};

void log_vegetation_result(const VegetationAuthoringResult& result) {
    if (result.ok) {
        AURORE_LOG_INFO("Editor", "Vegetation: {}", result.message);
    } else {
        AURORE_LOG_WARN("Editor", "Vegetation: {}", result.message);
    }
}

void track_vegetation_widget(const ecs::Registry& registry, ecs::Entity entity,
                             EditHistory& history, int widget, const world::Vegetation& before) {
    if (ImGui::IsItemActivated()) {
        history.begin_vegetation_edit(registry, entity, before);
        g_open_widget = widget;
    }
    if (ImGui::IsItemDeactivated() && g_open_widget == widget) {
        history.end_vegetation_edit(registry);
        g_open_widget = kNoWidget;
    }
}

// The vegetation's action chosen this frame, run after its widgets so no widget holds a reference
// to a replaced plant type list.
struct VegetationActionRequest {
    enum class Kind : std::uint8_t { None, AddType, RemoveType, Scatter, Remove };
    Kind kind = Kind::None;
    std::optional<std::uint32_t> plant_type = std::nullopt; // Scatter: nullopt is every type
    ecs::Entity model = ecs::kNullEntity;
};

// The scene's wind (ADR-0037 section 5), shared with the fog: one drag is one entry.
void draw_wind_widgets(scene_io::Scene& scene, EditHistory& history) {
    world::WindSettings wind = scene.wind();
    const auto coalesce = [&](bool changed) {
        if (ImGui::IsItemActivated()) {
            history.begin_environment_edit(scene.registry());
        }
        if (changed) {
            set_scene_wind(scene, history, wind);
        }
        if (ImGui::IsItemDeactivated()) {
            history.end_environment_edit();
        }
    };
    coalesce(ImGui::DragFloat3("Wind (m/s)", wind.velocity.data(), 0.05F, -100.0F, 100.0F, "%.2f"));
    coalesce(ImGui::SliderFloat("Gustiness", &wind.gustiness, 0.0F, 1.0F, "%.2f",
                                ImGuiSliderFlags_AlwaysClamp));
    ImGui::TextDisabled("The plants and the grass bend in this wind; the fog drifts with it.");
}

// The vegetation (ADR-0037 sections 4-7): why it is not drawn, its counts, the scene wind, the
// grass, the plant brush, the plant types with their rules, the scatter actions and its removal.
// The data actions are disabled with the Play refusal while playing.
bool draw_vegetation_inspector(ecs::Registry& registry, ecs::Entity entity, EditHistory& history,
                               MaterialInspectorContext& context) {
    if (const world::VegetationChoice choice = world::choose_vegetation(registry);
        choice.entity != entity) {
        ImGui::PushStyleColor(ImGuiCol_Text, kWarningColor);
        ImGui::TextWrapped("Entity %u has the scene's vegetation (one per scene): this one is not "
                           "drawn.",
                           choice.entity.index);
        ImGui::PopStyleColor();
    }
    const bool data_locked = context.vegetation_refusal.has_value();
    bool changed = false;
    VegetationActionRequest action;
    world::Vegetation& vegetation = registry.get<world::Vegetation>(entity);

    const auto float_widget = [&](const char* label, float* value, float speed, float low,
                                  float high, const char* format, int widget) {
        const world::Vegetation before = vegetation_settings(vegetation);
        const bool edited =
            ImGui::DragFloat(label, value, speed, low, high, format, ImGuiSliderFlags_AlwaysClamp);
        if (edited) {
            clamp_vegetation_settings(vegetation);
        }
        track_vegetation_widget(registry, entity, history, widget, before);
        changed |= edited;
    };
    const auto checkbox = [&](const char* label, bool* value) {
        const world::Vegetation before = vegetation_settings(vegetation);
        if (ImGui::Checkbox(label, value)) {
            history.record_vegetation_settings(entity, before, vegetation);
            changed = true;
        }
    };

    ImGui::Text("%zu plants, %zu plant types", vegetation.instances.size(),
                vegetation.plant_types.size());

    if (context.scene != nullptr && ImGui::TreeNodeEx("Wind", ImGuiTreeNodeFlags_DefaultOpen)) {
        draw_wind_widgets(*context.scene, history);
        ImGui::TreePop();
    }

    if (ImGui::TreeNodeEx("Grass", ImGuiTreeNodeFlags_DefaultOpen)) {
        world::GrassSettings& grass = vegetation.grass;
        checkbox("Enabled##grass", &grass.enabled);
        for (std::uint32_t layer = 0; layer < world::kTerrainLayerCount; ++layer) {
            const std::string label =
                std::string(kTerrainLayerNames.at(layer)) + " (blades/m²)##grass";
            float_widget(label.c_str(), &grass.layer_density.at(layer), 0.5F, 0.0F,
                         world::kMaxGrassDensity, "%.1f",
                         kGrassDensityWidgetBase + static_cast<int>(layer));
        }
        float_widget("Height Min (m)##grass", &grass.height_min, 0.005F, kMinAuthoredGrassBladeSize,
                     world::kMaxGrassBladeSize, "%.3f", kGrassHeightMinWidget);
        float_widget("Height Max (m)##grass", &grass.height_max, 0.005F, grass.height_min,
                     world::kMaxGrassBladeSize, "%.3f", kGrassHeightMaxWidget);
        float_widget("Width Min (m)##grass", &grass.width_min, 0.001F, kMinAuthoredGrassBladeSize,
                     world::kMaxGrassBladeSize, "%.3f", kGrassWidthMinWidget);
        float_widget("Width Max (m)##grass", &grass.width_max, 0.001F, grass.width_min,
                     world::kMaxGrassBladeSize, "%.3f", kGrassWidthMaxWidget);
        float_widget("Colour Variation##grass", &grass.color_variation, 0.005F, 0.0F, 1.0F, "%.2f",
                     kGrassColorVariationWidget);
        float_widget("Draw Distance (m)##grass", &grass.draw_distance, 0.5F,
                     kMinAuthoredGrassDrawDistance, world::kMaxGrassDrawDistance, "%.1f",
                     kGrassDrawDistanceWidget);
        ImGui::TextDisabled("The grass grows from the terrain's layers; paint them to move it.");
        ImGui::TreePop();
    }

    // The plant brush: editor state, not scene data, so not undoable; its strokes are.
    if (context.plant_tool != nullptr &&
        ImGui::TreeNodeEx("Plant Brush", ImGuiTreeNodeFlags_DefaultOpen)) {
        PlantToolState& tool = *context.plant_tool;
        ImGui::BeginDisabled(data_locked);
        ImGui::Checkbox("Brush Tool##plants", &tool.active);
        ImGui::EndDisabled();
        if (data_locked) {
            tool.active = false;
        }
        int mode = static_cast<int>(tool.settings.mode);
        ImGui::RadioButton("Add##plants", &mode, static_cast<int>(PlantBrushMode::Add));
        ImGui::SameLine();
        ImGui::RadioButton("Erase##plants", &mode, static_cast<int>(PlantBrushMode::Erase));
        tool.settings.mode = static_cast<PlantBrushMode>(mode);
        const bool all_types =
            tool.settings.mode == PlantBrushMode::Erase && tool.settings.erase_all_types;
        const std::string current_type = all_types ? std::string("All types")
                                         : tool.settings.plant_type < vegetation.plant_types.size()
                                             ? vegetation.plant_types[tool.settings.plant_type].name
                                             : std::string("None");
        if (ImGui::BeginCombo("Plant Type##plants", current_type.c_str())) {
            if (tool.settings.mode == PlantBrushMode::Erase &&
                ImGui::Selectable("All types", all_types)) {
                tool.settings.erase_all_types = true;
            }
            for (std::uint32_t i = 0; i < vegetation.plant_types.size(); ++i) {
                ImGui::PushID(static_cast<int>(i));
                if (ImGui::Selectable(vegetation.plant_types[i].name.c_str(),
                                      !all_types && tool.settings.plant_type == i)) {
                    tool.settings.plant_type = i;
                    tool.settings.erase_all_types = false;
                }
                ImGui::PopID();
            }
            ImGui::EndCombo();
        }
        ImGui::DragFloat("Brush Radius (m)##plants", &tool.settings.radius, 0.1F,
                         kMinPlantBrushRadius, kMaxPlantBrushRadius, "%.1f",
                         ImGuiSliderFlags_AlwaysClamp);
        if (tool.settings.mode == PlantBrushMode::Add) {
            ImGui::DragFloat("Density (per 100 m²)##plants", &tool.settings.density, 0.1F, 0.01F,
                             world::kMaxPlantDensity, "%.2f",
                             ImGuiSliderFlags_AlwaysClamp | ImGuiSliderFlags_Logarithmic);
        }
        tool.settings = clamp_plant_brush(tool.settings);
        ImGui::TextDisabled("With the tool on, left-drag on the terrain in a view adds or erases "
                            "plants (one undo step per stroke) instead of selecting.");
        ImGui::TreePop();
    }

    if (ImGui::TreeNodeEx("Plant Types", ImGuiTreeNodeFlags_DefaultOpen)) {
        for (std::uint32_t i = 0; i < vegetation.plant_types.size(); ++i) {
            world::PlantType& type = vegetation.plant_types[i];
            const int base = kPlantTypeWidgetBase + (kPlantTypeWidgetStride * static_cast<int>(i));
            ImGui::PushID(static_cast<int>(i));
            const std::size_t count = static_cast<std::size_t>(std::ranges::count_if(
                vegetation.instances,
                [i](const world::PlantInstance& instance) { return instance.plant_type == i; }));
            const std::string node = type.name + " (" + std::to_string(count) + " plants)###type";
            if (ImGui::TreeNode(node.c_str())) {
                ImGui::TextDisabled("%zu parts", type.parts.size());
                float_widget("Draw Distance (m)", &type.draw_distance, 0.5F,
                             kMinAuthoredPlantDrawDistance, world::kMaxPlantDrawDistance, "%.1f",
                             base + kPlantDrawDistance);
                checkbox("Cast Shadows", &type.cast_shadows);
                float_widget("Stiffness", &type.stiffness, 0.005F, 0.0F, 1.0F, "%.2f",
                             base + kPlantStiffness);
                checkbox("Tree (trunk collides in Play)", &type.tree);
                if (type.tree) {
                    if (auto* box = std::get_if<physics::BoxShape>(&type.trunk.shape)) {
                        const world::Vegetation before = vegetation_settings(vegetation);
                        const bool edited =
                            ImGui::DragFloat3("Trunk Half Extents (m)", &box->half_extents.x, 0.01F,
                                              kMinAuthoredTrunkSize, kMaxAuthoredTrunkSize, "%.2f",
                                              ImGuiSliderFlags_AlwaysClamp);
                        if (edited) {
                            clamp_vegetation_settings(vegetation);
                        }
                        track_vegetation_widget(registry, entity, history, base + kPlantTrunkSize,
                                                before);
                        changed |= edited;
                    } else if (auto* sphere =
                                   std::get_if<physics::SphereShape>(&type.trunk.shape)) {
                        float_widget("Trunk Radius (m)", &sphere->radius, 0.01F,
                                     kMinAuthoredTrunkSize, kMaxAuthoredTrunkSize, "%.2f",
                                     base + kPlantTrunkSize);
                    }
                    const world::Vegetation before = vegetation_settings(vegetation);
                    const bool edited = ImGui::DragFloat3(
                        "Trunk Centre (m)", &type.trunk.center.x, 0.01F, -kMaxAuthoredTrunkSize,
                        kMaxAuthoredTrunkSize, "%.2f", ImGuiSliderFlags_AlwaysClamp);
                    if (edited) {
                        clamp_vegetation_settings(vegetation);
                    }
                    track_vegetation_widget(registry, entity, history, base + kPlantTrunkCenter,
                                            before);
                    changed |= edited;
                }
                if (ImGui::TreeNodeEx("Scatter Rules", ImGuiTreeNodeFlags_DefaultOpen)) {
                    world::PlantScatterRules& rules = type.scatter;
                    for (std::uint32_t layer = 0; layer < world::kTerrainLayerCount; ++layer) {
                        const std::string label =
                            std::string(kTerrainLayerNames.at(layer)) + " (per 100 m²)";
                        float_widget(label.c_str(), &rules.layer_density.at(layer), 0.1F, 0.0F,
                                     world::kMaxPlantDensity, "%.2f",
                                     base + kPlantDensityBase + static_cast<int>(layer));
                    }
                    float_widget("Slope Min (deg)", &rules.slope_min_degrees, 0.1F, 0.0F, 90.0F,
                                 "%.1f", base + kPlantSlopeMin);
                    float_widget("Slope Max (deg)", &rules.slope_max_degrees, 0.1F,
                                 rules.slope_min_degrees, 90.0F, "%.1f", base + kPlantSlopeMax);
                    float_widget("Height Min", &rules.height_min, 0.002F, 0.0F, 1.0F, "%.3f",
                                 base + kPlantHeightMin);
                    float_widget("Height Max", &rules.height_max, 0.002F, rules.height_min, 1.0F,
                                 "%.3f", base + kPlantHeightMax);
                    float_widget("Scale Min", &rules.scale_min, 0.005F, world::kMinPlantScale,
                                 world::kMaxPlantScale, "%.2f", base + kPlantScaleMin);
                    float_widget("Scale Max", &rules.scale_max, 0.005F, rules.scale_min,
                                 world::kMaxPlantScale, "%.2f", base + kPlantScaleMax);
                    float_widget("Min Spacing (m)", &rules.min_spacing, 0.05F, 0.0F,
                                 world::kMaxPlantSpacing, "%.2f", base + kPlantSpacing);
                    {
                        const world::Vegetation before = vegetation_settings(vegetation);
                        changed |= ImGui::InputScalar("Seed", ImGuiDataType_U32, &rules.seed);
                        track_vegetation_widget(registry, entity, history, base + kPlantSeed,
                                                before);
                    }
                    ImGui::TreePop();
                }
                ImGui::BeginDisabled(data_locked);
                if (ImGui::Button("Scatter This Type")) {
                    action = {.kind = VegetationActionRequest::Kind::Scatter, .plant_type = i};
                }
                ImGui::SameLine();
                if (ImGui::Button("Remove Type")) {
                    action = {.kind = VegetationActionRequest::Kind::RemoveType, .plant_type = i};
                }
                ImGui::EndDisabled();
                ImGui::TreePop();
            }
            ImGui::PopID();
        }

        ImGui::BeginDisabled(data_locked);
        if (ImGui::BeginCombo("Add Plant Type", "From a model in the scene...")) {
            for (const PlantModelCandidate& candidate : plant_model_candidates(registry)) {
                ImGui::PushID(static_cast<int>(candidate.entity.index));
                if (ImGui::Selectable(candidate.label.c_str())) {
                    action = {.kind = VegetationActionRequest::Kind::AddType,
                              .model = candidate.entity};
                }
                ImGui::PopID();
            }
            ImGui::EndCombo();
        }
        if (ImGui::Button("Scatter All by Rules")) {
            action = {.kind = VegetationActionRequest::Kind::Scatter};
        }
        ImGui::EndDisabled();
        ImGui::TextDisabled("A plant type draws like the model it was taken from (its meshes and "
                            "materials); Scatter replaces that type's plants over the terrain.");
        ImGui::TreePop();
    }

    ImGui::BeginDisabled(data_locked);
    if (ImGui::Button("Remove Vegetation")) {
        action = {.kind = VegetationActionRequest::Kind::Remove};
    }
    ImGui::EndDisabled();
    if (data_locked) {
        ImGui::TextDisabled("%s", context.vegetation_refusal->c_str());
    }

    // `vegetation` is not used below: an action may replace or remove the component.
    std::optional<VegetationAuthoringResult> result;
    switch (action.kind) {
    case VegetationActionRequest::Kind::AddType:
        result = add_plant_type(registry, history, entity, action.model);
        break;
    case VegetationActionRequest::Kind::RemoveType:
        result = remove_plant_type(registry, history, entity, action.plant_type.value_or(0));
        break;
    case VegetationActionRequest::Kind::Scatter:
        result = scatter_by_rules(registry, history, entity, action.plant_type);
        break;
    case VegetationActionRequest::Kind::Remove:
        result = remove_vegetation(registry, history, entity);
        break;
    case VegetationActionRequest::Kind::None:
        break;
    }
    if (result.has_value()) {
        log_vegetation_result(*result);
        context.report_vegetation(result->ok, result->message);
        changed |= result->ok;
    }
    if (!context.vegetation_status.empty() && registry.has<world::Vegetation>(entity)) {
        ImGui::PushStyleColor(ImGuiCol_Text, context.vegetation_status_ok
                                                 ? ImGui::GetStyleColorVec4(ImGuiCol_Text)
                                                 : kWarningColor);
        ImGui::TextWrapped("%s", context.vegetation_status.c_str());
        ImGui::PopStyleColor();
    }
    return changed;
}

// The "Add Component" menu (ADR-0025 section 7, ADR-0028 section 4, ADR-0029 section 1, ADR-0035
// section 4, ADR-0037 section 7): Rigid Body, Collider > Box/Sphere, Character Controller, Camera,
// Terrain and Vegetation, each offered only while the entity does not have it (Terrain and
// Vegetation also only while the scene has none and outside Play).
void draw_add_component_menu(ecs::Registry& registry, ecs::Entity entity, EditHistory& history,
                             MaterialInspectorContext& context) {
    if (ImGui::Button("Add Component")) {
        ImGui::OpenPopup("AddComponent");
    }
    if (!ImGui::BeginPopup("AddComponent")) {
        return;
    }
    if (ImGui::MenuItem("Rigid Body", nullptr, false, !registry.has<world::RigidBody>(entity))) {
        static_cast<void>(add_rigid_body(registry, history, entity));
    }
    if (ImGui::BeginMenu("Collider", !registry.has<world::Collider>(entity))) {
        if (ImGui::MenuItem("Box")) {
            static_cast<void>(
                add_collider(registry, context.assets, history, entity, ColliderShapeKind::Box));
        }
        if (ImGui::MenuItem("Sphere")) {
            static_cast<void>(
                add_collider(registry, context.assets, history, entity, ColliderShapeKind::Sphere));
        }
        ImGui::EndMenu();
    }
    if (ImGui::MenuItem("Character Controller", nullptr, false,
                        !registry.has<world::CharacterController>(entity))) {
        static_cast<void>(add_character_controller(registry, history, entity));
    }
    if (ImGui::MenuItem("Camera", nullptr, false, !registry.has<world::Camera>(entity))) {
        static_cast<void>(add_camera(registry, history, entity));
    }
    if (ImGui::MenuItem("Terrain", nullptr, false,
                        !world::choose_terrain(registry).found &&
                            !context.terrain_refusal.has_value())) {
        const std::uint64_t pushes = history.pushes();
        const TerrainAuthoringResult result = add_terrain(registry, history, entity);
        log_terrain_result(result);
        context.report_terrain(result.ok, result.message);
        if (result.ok) {
            static_cast<void>(resnap_plants(registry, history, pushes));
        }
    }
    if (ImGui::MenuItem("Vegetation", nullptr, false,
                        !world::choose_vegetation(registry).found &&
                            !context.vegetation_refusal.has_value())) {
        const VegetationAuthoringResult result = add_vegetation(registry, history, entity);
        log_vegetation_result(result);
        context.report_vegetation(result.ok, result.message);
    }
    ImGui::EndPopup();
}

// The name field's pending edit (see NameEditSession for the commit/discard rules).
NameEditSession g_name_edit;

void draw_name_field(ecs::Registry& registry, EditHistory& history, ecs::Entity selected,
                     std::uint64_t scene_epoch) {
    NameEditSession& edit = g_name_edit;
    edit.sync_idle_buffer(registry, selected, scene_epoch);

    // A distinct ImGui ID per entity (index + generation): when the selection changes
    // while the field is active, the old widget's deactivation must not be delivered to
    // the new entity's freshly loaded buffer (it would commit the old text to it).
    // reconcile() commits the abandoned edit to the entity it was typed for.
    const std::string hint = unnamed_entity_label(selected);
    ImGui::PushID(static_cast<int>(selected.index));
    ImGui::PushID(static_cast<int>(selected.generation));
    ImGui::InputTextWithHint("Name", hint.c_str(), edit.buffer(), edit.capacity());
    if (ImGui::IsItemActivated()) {
        edit.mark_editing();
    }
    edit.settle(registry, history, ImGui::IsItemActive());
    ImGui::PopID();
    ImGui::PopID();
}

} // namespace

const std::vector<ComponentInspectorEntry>& component_inspector_registry() {
    static const std::vector<ComponentInspectorEntry> registry = {
        ComponentInspectorEntry{
            .name = "Transform",
            .has = has_transform,
            .draw = draw_transform_inspector,
        },
        ComponentInspectorEntry{
            .name = "Light",
            .has = has_light,
            .draw = draw_light_inspector,
        },
        ComponentInspectorEntry{
            .name = "Material",
            .has = has_material_target,
            .draw = draw_material_inspector,
        },
        ComponentInspectorEntry{
            .name = "Rigid Body",
            .has = has_rigid_body,
            .draw = draw_rigid_body_inspector,
        },
        ComponentInspectorEntry{
            .name = "Collider",
            .has = has_collider,
            .draw = draw_collider_inspector,
        },
        ComponentInspectorEntry{
            .name = "Character Controller",
            .has = has_character_controller,
            .draw = draw_character_controller_inspector,
        },
        ComponentInspectorEntry{
            .name = "Camera",
            .has = has_camera,
            .draw = draw_camera_inspector,
        },
        ComponentInspectorEntry{
            .name = "Terrain",
            .has = has_terrain_component,
            .draw = draw_terrain_inspector,
        },
        ComponentInspectorEntry{
            .name = "Vegetation",
            .has = has_vegetation_component,
            .draw = draw_vegetation_inspector,
        },
    };
    return registry;
}

void draw_inspector_panel(scene_io::Scene& current_scene, ecs::Entity selected,
                          std::uint64_t scene_epoch, EditHistory& history,
                          MaterialInspectorContext& materials) {
    // A widget that was active and then not submitted (the selection moved on mid-drag) never
    // reports its deactivation: close its interaction once nothing is active any more.
    if (g_open_widget != kNoWidget && !ImGui::IsAnyItemActive()) {
        history.end_transform_edit(current_scene.registry());
        history.end_light_edit(current_scene.registry());
        history.end_physics_edit(current_scene.registry());
        const std::uint64_t pushes = history.pushes();
        history.end_terrain_edit(current_scene.registry());
        static_cast<void>(resnap_plants(current_scene.registry(), history, pushes));
        history.end_vegetation_edit(current_scene.registry());
        history.end_material_edit();
        g_open_widget = kNoWidget;
    }
    materials.scene = &current_scene;
    g_name_edit.reconcile(current_scene.registry(), history, selected, scene_epoch);

    ImGui::Begin("Inspector");

    if (!current_scene.registry().valid(selected)) {
        ImGui::TextUnformatted("No entity selected.");
        ImGui::End();
        return;
    }

    ImGui::TextDisabled("Entity %u", selected.index);
    draw_name_field(current_scene.registry(), history, selected, scene_epoch);
    ImGui::Separator();

    for (const auto& entry : component_inspector_registry()) {
        if (entry.has(current_scene.registry(), selected)) {
            if (ImGui::CollapsingHeader(entry.name.c_str(), ImGuiTreeNodeFlags_DefaultOpen)) {
                // One ID scope per section: widgets of different sections may share a label
                // (the collider's and the character's "Radius (m)").
                ImGui::PushID(entry.name.c_str());
                entry.draw(current_scene.registry(), selected, history, materials);
                ImGui::PopID();
            }
        }
    }

    ImGui::Separator();
    draw_add_component_menu(current_scene.registry(), selected, history, materials);

    ImGui::End();
}

} // namespace aurore::editor
