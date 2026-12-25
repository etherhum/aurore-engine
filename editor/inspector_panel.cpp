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
#include <format>
#include <glm/gtc/quaternion.hpp>
#include <glm/gtx/quaternion.hpp>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <variant>

#include "camera_authoring.hpp"
#include "edit_history.hpp"
#include "entity_name.hpp"
#include "environment_panel.hpp"
#include "kit/input.hpp"
#include "kit/menus.hpp"
#include "kit/widgets.hpp"
#include "light_feed.hpp"
#include "material_authoring.hpp"
#include "physics_authoring.hpp"
#include "sky_panel.hpp"
#include "terrain_authoring.hpp"
#include "vegetation_authoring.hpp"

namespace aurore::editor {

namespace {

// The three numbers of a vector, for a widget that edits them.
std::span<float, 3> xyz(core::Vec3& value) {
    return std::span<float, 3>(&value.x, 3);
}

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

// At the right of the fields: the longest labels fit.
constexpr float kLabelRoom = 170.0F;

// Called right after a transform widget is submitted. One interaction (activation to
// deactivation; a drag or a typed value) is one history entry; `before_widget` is the
// Transform as it was before the widget could change it this frame.
void track_transform_widget(ecs::Registry& registry, ecs::Entity entity, EditHistory& history,
                            int widget, const world::Transform& before_widget) {
    if (kit::item_activated()) {
        history.begin_transform_edit(registry, entity, before_widget);
        g_open_widget = widget;
    }
    if (kit::item_deactivated() && g_open_widget == widget) {
        history.end_transform_edit(registry);
        g_open_widget = kNoWidget;
    }
}

bool draw_transform_inspector(ecs::Registry& registry, ecs::Entity entity, EditHistory& history,
                              MaterialInspectorContext& /*materials*/) {
    world::Transform& transform = registry.get<world::Transform>(entity);
    bool changed = false;

    world::Transform before = transform;
    changed |= kit::drag3("Position", xyz(transform.position), {.speed = 0.05F});
    track_transform_widget(registry, entity, history, 0, before);

    before = transform;
    glm::vec3 euler_degrees = glm::degrees(glm::eulerAngles(transform.rotation));
    if (kit::drag3("Rotation", xyz(euler_degrees), {.speed = 1.0F})) {
        transform.rotation = glm::quat(glm::radians(euler_degrees));
        changed = true;
    }
    track_transform_widget(registry, entity, history, 1, before);

    before = transform;
    changed |= kit::drag3("Scale", xyz(transform.scale), {.speed = 0.05F});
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
    if (kit::item_activated()) {
        history.begin_light_edit(registry, entity, before_widget);
        g_open_widget = widget;
    }
    if (kit::item_deactivated() && g_open_widget == widget) {
        history.end_light_edit(registry);
        g_open_widget = kNoWidget;
    }
}

bool draw_light_inspector(ecs::Registry& registry, ecs::Entity entity, EditHistory& history,
                          MaterialInspectorContext& /*materials*/) {
    world::Light& light = registry.get<world::Light>(entity);
    bool changed = false;

    // The type is fixed at creation (ADR-0020 section 7).
    kit::text_muted(light.type == world::LightType::Point ? "Type: Point" : "Type: Directional");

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
    if (color_edited && !history.light_edit_open() && !kit::item_active() &&
        !kit::item_deactivated()) {
        history.begin_light_edit(registry, entity, before);
        g_open_widget = kLightColorWidget;
    }

    before = light;
    // Physical units (ADR-0033 section 5): lux for a directional light, candela for a point light.
    // The values are large, so the drag speed follows the value.
    const bool intensity_edited =
        kit::drag(light.type == world::LightType::Point ? "Intensity (cd)###LightIntensity"
                                                        : "Intensity (lux)###LightIntensity",
                  light.intensity,
                  {.speed = std::max(1.0F, light.intensity * 0.005F),
                   .limits = kit::Limits{0.0F, kMaxLightIntensity},
                   .decimals = 0,
                   .keep_precision = true});
    if (intensity_edited) {
        clamp_light_values(light);
    }
    changed |= intensity_edited;
    track_light_widget(registry, entity, history, kLightIntensityWidget, before);

    if (light.type == world::LightType::Point) {
        before = light;
        const bool range_edited = kit::drag("Range", light.range,
                                            {.speed = 0.05F,
                                             .limits = kit::Limits{kMinPointLightRange, 1000.0F},
                                             .decimals = 2,
                                             .unit = "m"});
        if (range_edited) {
            clamp_light_values(light);
        }
        changed |= range_edited;
        track_light_widget(registry, entity, history, kLightRangeWidget, before);
    } else {
        before = light;
        changed |= kit::checkbox("Cast Shadows", light.cast_shadows);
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

// Called right after a material value widget is submitted. The edit is applied to the resident
// material immediately (live feedback) and one history entry spans activation to deactivation.
void finish_material_widget(MaterialInspectorContext& context, EditHistory& history,
                            const ecs::Registry& registry, const core::AssetId& material,
                            int widget, bool edited, bool picker_popup,
                            const assets::MaterialAsset& before,
                            const assets::MaterialAsset& values) {
    if (kit::item_activated()) {
        history.begin_material_edit(registry, material, before);
        g_open_widget = widget;
    }
    // A colour swatch's picker popup edits through items the swatch does not report as
    // activated: open the interaction here so it is still one undo entry; it ends when no item
    // is active any more (draw_inspector_panel).
    if (edited && picker_popup && !history.material_edit_open() && !kit::item_active() &&
        !kit::item_deactivated()) {
        history.begin_material_edit(registry, material, before);
        g_open_widget = widget;
    }
    if (edited) {
        const AuthoringResult applied = apply_material_values(context.assets, material, values);
        if (!applied.ok) {
            context.report(false, applied.message);
        }
    }
    if (kit::item_deactivated() && g_open_widget == widget) {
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
        const kit::Scope id = kit::ids(static_cast<int>(i));
        kit::text(kSlotLabels[i]);
        kit::next_width(-90.0F);
        if (const kit::Scope list = kit::combo("##texture", current)) {
            if (kit::option("(none)", texture.is_null())) {
                const AuthoringResult result = set_material_texture(
                    context.assets, history, material, slot, core::AssetId::null());
                context.report(result.ok, result.message);
            }
            for (const assets::CatalogEntry& entry :
                 context.assets.database.catalog().entries_of_kind(assets::AssetKind::Texture)) {
                const std::string label = core::to_generic_utf8(entry.relative_path);
                if (kit::option(label, entry.id == texture)) {
                    const AuthoringResult result =
                        set_material_texture(context.assets, history, material, slot, entry.id);
                    context.report(result.ok, result.message);
                }
            }
        }
        kit::same_line();
        if (kit::button("Browse...")) {
            context.texture_pick = TexturePickRequest{.material = material, .slot = slot};
        }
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
    if (const kit::Scope list = kit::combo("Asset##material", label)) {
        if (kit::option("(none)", assigned.is_null())) {
            const AuthoringResult result =
                assign_material(manager, registry, history, entity, core::AssetId::null());
            context.report(result.ok, result.message);
            changed = true;
        }
        for (const assets::CatalogEntry& entry :
             manager.database.catalog().entries_of_kind(assets::AssetKind::Material)) {
            const std::string entry_label = core::to_generic_utf8(entry.relative_path);
            if (kit::option(entry_label, entry.id == assigned)) {
                const AuthoringResult result =
                    assign_material(manager, registry, history, entity, entry.id);
                context.report(result.ok, result.message);
                changed = true;
            }
        }
    }

    // Material asset editing writes asset files outside the Play copy: disabled while playing.
    const bool asset_editing_refused = context.edit_refusal.has_value();
    if (asset_editing_refused) {
        kit::paragraph(*context.edit_refusal, kit::style().warning);
    }
    {
        const kit::Scope off = kit::disabled(asset_editing_refused);
        static std::array<char, 65> new_material_name{};
        kit::text_field("##new_material_name", new_material_name, "New material name");
        kit::same_line();
        if (kit::button("New Material")) {
            const AuthoringResult result = create_and_assign_material(
                manager, registry, history, entity, std::string_view(new_material_name.data()));
            context.report(result.ok, result.message);
            if (result.ok) {
                new_material_name.fill('\0');
            }
            changed = true;
        }

        if (!assigned.is_null() && resident == nullptr) {
            kit::paragraph("Unresolved reference " + assigned.to_string() +
                               ": drawn with the error material; the reference is kept and saved.",
                           kit::style().warning);
        }

        if (resident != nullptr) {
            if (resident->dirty) {
                kit::paragraph("* unsaved changes (File > Save writes the material file)",
                               kit::style().warning);
            }
            const assets::MaterialAsset before = resident->asset;
            assets::MaterialAsset values = before;

            bool edited = kit::color_edit("Base Color Factor", values.base_color_factor,
                                          kit::ColorNumbers::Bytes, true);
            finish_material_widget(context, history, registry, assigned, kMaterialColorWidget,
                                   edited, true, before, values);
            changed |= edited;

            edited = kit::slider("Roughness", values.roughness_factor,
                                 {.limits = kit::Limits{0.0F, 1.0F}});
            finish_material_widget(context, history, registry, assigned, kMaterialRoughnessWidget,
                                   edited, false, before, values);
            changed |= edited;

            edited = kit::slider("Metallic", values.metallic_factor,
                                 {.limits = kit::Limits{0.0F, 1.0F}});
            finish_material_widget(context, history, registry, assigned, kMaterialMetallicWidget,
                                   edited, false, before, values);
            changed |= edited;

            edited = kit::drag("Normal Scale", values.normal_scale,
                               {.speed = kNormalScaleSpeed,
                                .limits = kit::Limits{0.0F, kMaxNormalScale},
                                .decimals = 2});
            finish_material_widget(context, history, registry, assigned, kMaterialNormalScaleWidget,
                                   edited, false, before, values);
            changed |= edited;

            edited = kit::slider("Occlusion Strength", values.occlusion_strength,
                                 {.limits = kit::Limits{0.0F, 1.0F}});
            finish_material_widget(context, history, registry, assigned, kMaterialOcclusionWidget,
                                   edited, false, before, values);
            changed |= edited;

            // Foliage (ADR-0037 section 2): a cut-out alpha mask, both faces drawn, sun
            // transmission.
            bool masked = values.alpha_mode == assets::AlphaMode::Mask;
            edited = kit::checkbox("Alpha Mask", masked);
            values.alpha_mode = masked ? assets::AlphaMode::Mask : assets::AlphaMode::Opaque;
            finish_material_widget(context, history, registry, assigned, kMaterialAlphaMaskWidget,
                                   edited, false, before, values);
            changed |= edited;

            {
                const kit::Scope unmasked =
                    kit::disabled(values.alpha_mode != assets::AlphaMode::Mask);
                edited = kit::slider("Alpha Cutoff", values.alpha_cutoff,
                                     {.limits = kit::Limits{0.0F, 1.0F}});
                finish_material_widget(context, history, registry, assigned,
                                       kMaterialAlphaCutoffWidget, edited, false, before, values);
                changed |= edited;
            }

            edited = kit::checkbox("Double Sided", values.double_sided);
            finish_material_widget(context, history, registry, assigned, kMaterialDoubleSidedWidget,
                                   edited, false, before, values);
            changed |= edited;

            edited = kit::slider("Translucency", values.translucency,
                                 {.limits = kit::Limits{0.0F, 1.0F}});
            finish_material_widget(context, history, registry, assigned,
                                   kMaterialTranslucencyWidget, edited, false, before, values);
            changed |= edited;

            kit::separator();
            draw_texture_slots(context, history, assigned, *resident);
        }
    }

    if (!context.status.empty()) {
        kit::paragraph(context.status,
                       context.status_ok ? kit::style().text_muted : kit::style().bad);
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
    if (kit::item_activated()) {
        history.begin_physics_edit(registry, entity, before_widget);
        g_open_widget = widget;
    }
    if (kit::item_deactivated() && g_open_widget == widget) {
        history.end_physics_edit(registry);
        g_open_widget = kNoWidget;
    }
}

// The eligibility rule of ADR-0013/0025, explained when the entity does not become a body.
void draw_physics_status(const ecs::Registry& registry, ecs::Entity entity) {
    if (const std::optional<std::string_view> message = physics_status_message(registry, entity)) {
        kit::paragraph(*message, kit::style().warning);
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
    if (const kit::Scope list = kit::combo("Motion", current_label)) {
        for (std::size_t i = 0; i < kMotionTypes.size(); ++i) {
            if (kit::option(kMotionLabels[i], kMotionTypes[i] == current)) {
                changed |= set_motion_type(registry, history, entity, kMotionTypes[i]);
            }
        }
    }

    world::RigidBody& body = registry.get<world::RigidBody>(entity);
    const auto value_widget = [&](const char* label, float* value, float low, float high,
                                  int decimals, bool logarithmic, int widget) {
        const PhysicsState before = capture_physics(registry, entity);
        const bool edited = kit::drag(label, *value,
                                      {.speed = kPhysicsDragSpeed,
                                       .limits = kit::Limits{low, high},
                                       .decimals = decimals,
                                       .logarithmic = logarithmic});
        if (edited) {
            clamp_rigid_body(body);
        }
        track_physics_widget(registry, entity, history, widget, before);
        changed |= edited;
    };
    value_widget("Mass (kg)", &body.mass, kMinMass, kMaxMass, 3, true, kMassWidget);
    value_widget("Friction", &body.friction, 0.0F, kMaxFriction, 3, false, kFrictionWidget);
    value_widget("Restitution", &body.restitution, 0.0F, kMaxRestitution, 3, false,
                 kRestitutionWidget);

    if (kit::button("Remove Rigid Body")) {
        changed |= remove_rigid_body(registry, history, entity);
    }
    return changed;
}

bool draw_collider_inspector(ecs::Registry& registry, ecs::Entity entity, EditHistory& history,
                             MaterialInspectorContext& context) {
    draw_physics_status(registry, entity);
    bool changed = false;

    const ColliderShapeKind kind = collider_shape_kind(registry.get<world::Collider>(entity));
    if (const kit::Scope list =
            kit::combo("Shape", kind == ColliderShapeKind::Box ? "Box" : "Sphere")) {
        if (kit::option("Box", kind == ColliderShapeKind::Box)) {
            changed |= set_collider_shape(registry, history, entity, ColliderShapeKind::Box);
        }
        if (kit::option("Sphere", kind == ColliderShapeKind::Sphere)) {
            changed |= set_collider_shape(registry, history, entity, ColliderShapeKind::Sphere);
        }
    }

    // Fetched after the shape selector, which may have replaced the shape alternative.
    world::Collider& collider = registry.get<world::Collider>(entity);
    PhysicsState before = capture_physics(registry, entity);
    bool edited = kit::drag3("Center (m)", xyz(collider.center),
                             {.speed = kPhysicsDragSpeed,
                              .limits = kit::Limits{-kMaxColliderCenter, kMaxColliderCenter}});
    if (edited) {
        clamp_collider(collider);
    }
    track_physics_widget(registry, entity, history, kCenterWidget, before);
    changed |= edited;

    before = capture_physics(registry, entity);
    if (auto* box = std::get_if<physics::BoxShape>(&collider.shape)) {
        edited = kit::drag3("Half Extents (m)", xyz(box->half_extents),
                            {.speed = kPhysicsDragSpeed,
                             .limits = kit::Limits{kMinColliderSize, kMaxColliderSize}});
        if (edited) {
            clamp_collider(collider);
        }
        track_physics_widget(registry, entity, history, kHalfExtentsWidget, before);
    } else if (auto* sphere = std::get_if<physics::SphereShape>(&collider.shape)) {
        edited = kit::drag("Radius (m)", sphere->radius,
                           {.speed = kPhysicsDragSpeed,
                            .limits = kit::Limits{kMinColliderSize, kMaxColliderSize}});
        if (edited) {
            clamp_collider(collider);
        }
        track_physics_widget(registry, entity, history, kRadiusWidget, before);
    }
    changed |= edited;

    if (registry.has<world::MeshRenderer>(entity)) {
        if (kit::button("Fit to Mesh")) {
            changed |= fit_collider_to_mesh(registry, context.assets, history, entity);
        }
        kit::same_line();
    }
    if (kit::button("Remove Collider")) {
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
        kit::paragraph(*message, kit::style().warning);
    }
    bool changed = false;
    world::CharacterController& controller = registry.get<world::CharacterController>(entity);
    const auto value_widget = [&](const char* label, float* value, float low, float high,
                                  int decimals, int widget) {
        const PhysicsState before = capture_physics(registry, entity);
        const bool edited = kit::drag(
            label, *value,
            {.speed = kPhysicsDragSpeed, .limits = kit::Limits{low, high}, .decimals = decimals});
        if (edited) {
            clamp_character(controller);
        }
        track_physics_widget(registry, entity, history, widget, before);
        changed |= edited;
    };
    value_widget("Radius (m)", &controller.radius, kMinCharacterRadius, kMaxCharacterRadius, 3,
                 kCharacterRadiusWidget);
    value_widget("Height (m)", &controller.height, 2.0F * controller.radius, kMaxCharacterHeight, 3,
                 kCharacterHeightWidget);
    value_widget("Walk Speed (m/s)", &controller.walk_speed, 0.0F, world::kMaxCharacterWalkSpeed, 2,
                 kCharacterWalkSpeedWidget);
    value_widget("Jump Height (m)", &controller.jump_height, 0.0F, kMaxCharacterJumpHeight, 3,
                 kCharacterJumpHeightWidget);
    value_widget("Max Slope (deg)", &controller.max_slope_degrees, kMinCharacterSlopeDegrees,
                 kMaxCharacterSlopeDegrees, 1, kCharacterSlopeWidget);
    value_widget("Step Height (m)", &controller.step_height, 0.0F, kMaxCharacterStepHeight, 3,
                 kCharacterStepHeightWidget);

    if (kit::button("Remove Character Controller")) {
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
        kit::paragraph(*message, kit::style().warning);
    }
    kit::hint("Play follows the character with it; its Transform is not used.");
    bool changed = false;
    world::Camera& camera = registry.get<world::Camera>(entity);
    const auto value_widget = [&](const char* label, float* value, float speed, float low,
                                  float high, int decimals, int widget) {
        const PhysicsState before = capture_physics(registry, entity);
        const bool edited =
            kit::drag(label, *value,
                      {.speed = speed, .limits = kit::Limits{low, high}, .decimals = decimals});
        if (edited) {
            clamp_camera(camera);
        }
        track_physics_widget(registry, entity, history, widget, before);
        changed |= edited;
    };
    value_widget("Field of View (deg)", &camera.fov_degrees, 0.1F, world::kMinCameraFovDegrees,
                 world::kMaxCameraFovDegrees, 1, kCameraFovWidget);
    value_widget("Near (m)", &camera.near_plane, 0.001F, kMinCameraNearPlane, kMaxCameraNearPlane,
                 3, kCameraNearWidget);
    value_widget("Far (m)", &camera.far_plane, 0.5F, camera.near_plane + kMinCameraPlaneGap,
                 kMaxCameraFarPlane, 1, kCameraFarWidget);
    value_widget("Distance (m)", &camera.distance, kPhysicsDragSpeed, world::kMinCameraDistance,
                 world::kMaxCameraDistance, 2, kCameraDistanceWidget);
    value_widget("Pivot Height (m)", &camera.pivot_height, kPhysicsDragSpeed, 0.0F,
                 world::kMaxCameraPivotHeight, 2, kCameraPivotHeightWidget);
    value_widget("Min Pitch (deg)", &camera.min_pitch_degrees, 0.1F, -world::kMaxCameraPitchDegrees,
                 camera.max_pitch_degrees - kMinCameraPitchGapDegrees, 1, kCameraMinPitchWidget);
    value_widget("Max Pitch (deg)", &camera.max_pitch_degrees, 0.1F,
                 camera.min_pitch_degrees + kMinCameraPitchGapDegrees,
                 world::kMaxCameraPitchDegrees, 1, kCameraMaxPitchWidget);
    value_widget("Sensitivity (rad/count)", &camera.sensitivity, 0.0001F, kMinCameraSensitivity,
                 world::kMaxCameraSensitivity, 4, kCameraSensitivityWidget);
    value_widget("Follow Damping (s)", &camera.follow_damping, kPhysicsDragSpeed, 0.0F,
                 world::kMaxCameraFollowDamping, 2, kCameraFollowDampingWidget);
    value_widget("Collision Radius (m)", &camera.collision_radius, 0.001F,
                 kMinCameraCollisionRadius, world::kMaxCameraCollisionRadius, 3,
                 kCameraCollisionRadiusWidget);

    if (kit::button("Remove Camera")) {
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
    if (kit::item_activated()) {
        history.begin_terrain_edit(registry, entity, before_widget);
        g_open_widget = widget;
    }
    if (kit::item_deactivated() && g_open_widget == widget) {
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

// The tool mode and its brush (0037:T003a, Paint 0037:T003b): editor state, not scene data, so
// not undoable.
void draw_sculpt_part(TerrainToolState& tool) {
    if (const kit::Scope part = kit::tree("Sculpt and Paint")) {
        kit::checkbox("Brush Tool", tool.active);
        std::size_t brush = static_cast<std::size_t>(tool.settings.brush);
        if (kit::choice("brush", kSculptBrushNames, brush)) {
            tool.settings.brush = static_cast<SculptBrush>(brush);
        }
        if (tool.settings.brush == SculptBrush::Paint) {
            std::size_t layer = tool.settings.layer;
            if (kit::choice("layer", kTerrainLayerNames, layer)) {
                tool.settings.layer = static_cast<std::uint32_t>(layer);
            }
        }
        kit::drag("Brush Radius (m)", tool.settings.radius,
                  {.speed = 0.1F,
                   .limits = kit::Limits{kMinSculptRadius, kMaxSculptRadius},
                   .decimals = 1});
        kit::slider("Brush Strength", tool.settings.strength,
                    {.limits = kit::Limits{kMinSculptStrength, kMaxSculptStrength}, .decimals = 2});
        kit::slider("Brush Falloff", tool.settings.falloff,
                    {.limits = kit::Limits{0.0F, 1.0F}, .decimals = 2});
        tool.settings = clamp_sculpt_settings(tool.settings);
        kit::hint("With the tool on, left-drag in a view sculpts or paints the chosen "
                  "layer (one undo step per stroke) instead of selecting.");
    }
}

// The terrain (ADR-0035 sections 4 and 5): why it is not drawn, its size and spacing, the
// generator with Regenerate and Import Height Map, the slope and height rules with Apply Rules, the
// four layers (maps, tiling, contrast, triplanar) and its removal. The data actions are disabled
// with the Play refusal while playing (Play never changes terrain data).
bool draw_terrain_inspector(ecs::Registry& registry, ecs::Entity entity, EditHistory& history,
                            MaterialInspectorContext& context) {
    if (const std::optional<std::string> message = terrain_status_message(registry, entity)) {
        kit::paragraph(*message, kit::style().warning);
    }
    const bool data_locked = context.terrain_refusal.has_value();
    bool changed = false;
    TerrainActionRequest action;
    world::Terrain& terrain = registry.get<world::Terrain>(entity);

    const auto float_widget = [&](const char* label, float* value, float speed, float low,
                                  float high, int decimals, int widget) {
        const world::Terrain before = terrain_settings(terrain);
        const bool edited =
            kit::drag(label, *value,
                      {.speed = speed, .limits = kit::Limits{low, high}, .decimals = decimals});
        if (edited) {
            clamp_terrain_settings(terrain);
        }
        track_terrain_widget(registry, entity, history, widget, before);
        changed |= edited;
    };

    kit::text(std::format("{0} x {0} samples, {1:.1f} m wide", terrain.sample_count,
                          world::terrain_extent(terrain)));
    {
        const kit::Scope off = kit::disabled(data_locked);
        const std::string current_count = std::to_string(terrain.sample_count);
        if (const kit::Scope list = kit::combo("Samples", current_count)) {
            for (const std::uint32_t count : kAuthoredTerrainSampleCounts) {
                const std::string label = std::to_string(count);
                if (kit::option(label, count == terrain.sample_count)) {
                    action = {.kind = TerrainActionRequest::Kind::Resize, .sample_count = count};
                }
            }
        }
    }
    float_widget("Spacing (m)", &terrain.spacing, 0.01F, world::kMinTerrainSpacing,
                 world::kMaxTerrainSpacing, 2, kTerrainSpacingWidget);
    float_widget("Height Scale (m)", &terrain.height_scale, 0.1F, kMinAuthoredTerrainHeightScale,
                 world::kMaxTerrainHeightScale, 1, kTerrainHeightScaleWidget);

    if (context.terrain_tool != nullptr) {
        draw_sculpt_part(*context.terrain_tool);
    }
    if (const kit::Scope part = kit::tree("Generator")) {
        world::TerrainGenerator& generator = terrain.generator;
        {
            const world::Terrain before = terrain_settings(terrain);
            changed |= kit::number("Seed", generator.seed);
            track_terrain_widget(registry, entity, history, kTerrainSeedWidget, before);
        }
        {
            const world::Terrain before = terrain_settings(terrain);
            const bool edited =
                kit::slider("Octaves", generator.octaves, 1, world::kMaxTerrainOctaves);
            if (edited) {
                clamp_terrain_settings(terrain);
            }
            track_terrain_widget(registry, entity, history, kTerrainOctavesWidget, before);
            changed |= edited;
        }
        float_widget("Wavelength (m)", &generator.wavelength_meters, 1.0F,
                     kMinAuthoredTerrainWavelength, kMaxAuthoredTerrainWavelength, 0,
                     kTerrainWavelengthWidget);
        float_widget("Persistence", &generator.persistence, 0.005F, kMinAuthoredTerrainPersistence,
                     kMaxAuthoredTerrainPersistence, 3, kTerrainPersistenceWidget);
        float_widget("Lacunarity", &generator.lacunarity, 0.01F, kMinAuthoredTerrainLacunarity,
                     kMaxAuthoredTerrainLacunarity, 2, kTerrainLacunarityWidget);
        {
            const kit::Scope off = kit::disabled(data_locked);
            if (kit::button("Regenerate")) {
                action = {.kind = TerrainActionRequest::Kind::Regenerate};
            }
            kit::same_line();
            if (kit::button("Import Height Map...")) {
                context.terrain_pick = TerrainPickRequest{.entity = entity, .height_map = true};
            }
        }
        kit::hint("Regenerate and Import replace the heights and the weights.");
    }

    if (const kit::Scope part = kit::tree("Layer Rules")) {
        world::TerrainRules& rules = terrain.rules;
        float_widget("Rock Slope Min (deg)", &rules.rock_slope_min_degrees, 0.1F, 0.0F,
                     90.0F - kMinTerrainSlopeGapDegrees, 1, kTerrainRockSlopeMinWidget);
        float_widget("Rock Slope Max (deg)", &rules.rock_slope_max_degrees, 0.1F,
                     rules.rock_slope_min_degrees + kMinTerrainSlopeGapDegrees, 90.0F, 1,
                     kTerrainRockSlopeMaxWidget);
        float_widget("Grass Slope Min (deg)", &rules.grass_slope_min_degrees, 0.1F, 0.0F,
                     90.0F - kMinTerrainSlopeGapDegrees, 1, kTerrainGrassSlopeMinWidget);
        float_widget("Grass Slope Max (deg)", &rules.grass_slope_max_degrees, 0.1F,
                     rules.grass_slope_min_degrees + kMinTerrainSlopeGapDegrees, 90.0F, 1,
                     kTerrainGrassSlopeMaxWidget);
        float_widget("Grass Height Min", &rules.grass_height_min, 0.002F, 0.0F,
                     1.0F - kMinTerrainHeightGap, 3, kTerrainGrassHeightMinWidget);
        float_widget("Grass Height Max", &rules.grass_height_max, 0.002F,
                     rules.grass_height_min + kMinTerrainHeightGap, 1.0F, 3,
                     kTerrainGrassHeightMaxWidget);
        {
            const kit::Scope off = kit::disabled(data_locked);
            if (kit::button("Apply Rules")) {
                action = {.kind = TerrainActionRequest::Kind::ApplyRules};
            }
        }
        kit::hint("Apply Rules refills the layer weights from these rules.");
    }

    for (std::uint32_t layer_index = 0; layer_index < world::kTerrainLayerCount; ++layer_index) {
        const kit::Scope id = kit::ids(static_cast<int>(layer_index));
        if (const kit::Scope part = kit::tree(kTerrainLayerNames.at(layer_index), false)) {
            world::TerrainLayer& layer = terrain.layers.at(layer_index);
            for (std::size_t map_index = 0; map_index < kTerrainMaps.size(); ++map_index) {
                const TerrainLayerMap map = kTerrainMaps.at(map_index);
                const core::AssetId& texture = terrain_layer_map(layer, map);
                const kit::Scope map_id = kit::ids(static_cast<int>(map_index));
                const std::string label =
                    texture.is_null() ? std::string("None") : asset_label(context.assets, texture);
                kit::text(std::string(kTerrainMapNames.at(map_index)) + ": " + label);
                {
                    const kit::Scope off = kit::disabled(data_locked);
                    if (kit::button("Choose...")) {
                        context.terrain_pick = TerrainPickRequest{.entity = entity,
                                                                  .height_map = false,
                                                                  .layer = layer_index,
                                                                  .map = map};
                    }
                }
                if (!texture.is_null()) {
                    kit::same_line();
                    if (kit::button("Clear")) {
                        action = {.kind = TerrainActionRequest::Kind::ClearMap,
                                  .layer = layer_index,
                                  .map = map};
                    }
                }
            }
            const int widget_base = kTerrainLayerWidgetBase + (2 * static_cast<int>(layer_index));
            float_widget("Tiling (m)", &layer.tiling_meters, 0.05F, kMinAuthoredTerrainTiling,
                         kMaxAuthoredTerrainTiling, 2, widget_base);
            float_widget("Blend Contrast", &layer.blend_contrast, 0.005F, 0.0F, 1.0F, 3,
                         widget_base + 1);
            const world::Terrain before = terrain_settings(terrain);
            if (kit::checkbox("Triplanar", layer.triplanar)) {
                history.record_terrain_settings(entity, before, terrain);
                changed = true;
            }
        }
    }

    {
        const kit::Scope off = kit::disabled(data_locked);
        if (kit::button("Remove Terrain")) {
            action = {.kind = TerrainActionRequest::Kind::Remove};
        }
    }
    if (data_locked) {
        kit::hint(*context.terrain_refusal);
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
        kit::paragraph(context.terrain_status,
                       context.terrain_status_ok ? kit::style().text : kit::style().warning);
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
    if (kit::item_activated()) {
        history.begin_vegetation_edit(registry, entity, before);
        g_open_widget = widget;
    }
    if (kit::item_deactivated() && g_open_widget == widget) {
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

// The plant brush: editor state, not scene data, so not undoable; its strokes are.
void draw_plant_brush_part(PlantToolState& tool, const world::Vegetation& vegetation,
                           bool data_locked) {
    if (const kit::Scope part = kit::tree("Plant Brush")) {
        {
            const kit::Scope off = kit::disabled(data_locked);
            kit::checkbox("Brush Tool##plants", tool.active);
        }
        if (data_locked) {
            tool.active = false;
        }
        static constexpr std::array<const char*, 2> kModes = {"Add", "Erase"};
        std::size_t mode = tool.settings.mode == PlantBrushMode::Erase ? 1 : 0;
        if (kit::choice("mode", kModes, mode)) {
            tool.settings.mode = mode == 1 ? PlantBrushMode::Erase : PlantBrushMode::Add;
        }
        const bool all_types =
            tool.settings.mode == PlantBrushMode::Erase && tool.settings.erase_all_types;
        const std::string current_type = all_types ? std::string("All types")
                                         : tool.settings.plant_type < vegetation.plant_types.size()
                                             ? vegetation.plant_types[tool.settings.plant_type].name
                                             : std::string("None");
        if (const kit::Scope list = kit::combo("Plant Type##plants", current_type)) {
            if (tool.settings.mode == PlantBrushMode::Erase &&
                kit::option("All types", all_types)) {
                tool.settings.erase_all_types = true;
            }
            for (std::uint32_t i = 0; i < vegetation.plant_types.size(); ++i) {
                const kit::Scope id = kit::ids(static_cast<int>(i));
                if (kit::option(vegetation.plant_types[i].name,
                                !all_types && tool.settings.plant_type == i)) {
                    tool.settings.plant_type = i;
                    tool.settings.erase_all_types = false;
                }
            }
        }
        kit::drag("Brush Radius (m)##plants", tool.settings.radius,
                  {.speed = 0.1F,
                   .limits = kit::Limits{kMinPlantBrushRadius, kMaxPlantBrushRadius},
                   .decimals = 1});
        if (tool.settings.mode == PlantBrushMode::Add) {
            kit::drag("Density (per 100 m²)##plants", tool.settings.density,
                      {.speed = 0.1F,
                       .limits = kit::Limits{0.01F, world::kMaxPlantDensity},
                       .decimals = 2,
                       .logarithmic = true});
        }
        tool.settings = clamp_plant_brush(tool.settings);
        kit::hint("With the tool on, left-drag on the terrain in a view adds or erases "
                  "plants (one undo step per stroke) instead of selecting.");
    }
}

// The vegetation (ADR-0037 sections 4-7): why it is not drawn, its counts, the scene wind, the
// grass, the plant brush, the plant types with their rules, the scatter actions and its removal.
// The data actions are disabled with the Play refusal while playing.
bool draw_vegetation_inspector(ecs::Registry& registry, ecs::Entity entity, EditHistory& history,
                               MaterialInspectorContext& context) {
    if (const world::VegetationChoice choice = world::choose_vegetation(registry);
        choice.entity != entity) {
        kit::paragraph(
            std::format(
                "Entity {} has the scene's vegetation (one per scene): this one is not drawn.",
                choice.entity.index),
            kit::style().warning);
    }
    const bool data_locked = context.vegetation_refusal.has_value();
    bool changed = false;
    VegetationActionRequest action;
    world::Vegetation& vegetation = registry.get<world::Vegetation>(entity);

    const auto float_widget = [&](const char* label, float* value, float speed, float low,
                                  float high, int decimals, int widget) {
        const world::Vegetation before = vegetation_settings(vegetation);
        const bool edited =
            kit::drag(label, *value,
                      {.speed = speed, .limits = kit::Limits{low, high}, .decimals = decimals});
        if (edited) {
            clamp_vegetation_settings(vegetation);
        }
        track_vegetation_widget(registry, entity, history, widget, before);
        changed |= edited;
    };
    const auto checkbox = [&](const char* label, bool* value) {
        const world::Vegetation before = vegetation_settings(vegetation);
        if (kit::checkbox(label, *value)) {
            history.record_vegetation_settings(entity, before, vegetation);
            changed = true;
        }
    };

    kit::text(std::format("{} plants, {} plant types", vegetation.instances.size(),
                          vegetation.plant_types.size()));

    kit::hint("The wind is a setting of the scene: select Scene in the Hierarchy.");

    if (const kit::Scope part = kit::tree("Grass")) {
        world::GrassSettings& grass = vegetation.grass;
        checkbox("Enabled##grass", &grass.enabled);
        for (std::uint32_t layer = 0; layer < world::kTerrainLayerCount; ++layer) {
            const std::string label =
                std::string(kTerrainLayerNames.at(layer)) + " (blades/m²)##grass";
            float_widget(label.c_str(), &grass.layer_density.at(layer), 0.5F, 0.0F,
                         world::kMaxGrassDensity, 1,
                         kGrassDensityWidgetBase + static_cast<int>(layer));
        }
        float_widget("Height Min (m)##grass", &grass.height_min, 0.005F, kMinAuthoredGrassBladeSize,
                     world::kMaxGrassBladeSize, 3, kGrassHeightMinWidget);
        float_widget("Height Max (m)##grass", &grass.height_max, 0.005F, grass.height_min,
                     world::kMaxGrassBladeSize, 3, kGrassHeightMaxWidget);
        float_widget("Width Min (m)##grass", &grass.width_min, 0.001F, kMinAuthoredGrassBladeSize,
                     world::kMaxGrassBladeSize, 3, kGrassWidthMinWidget);
        float_widget("Width Max (m)##grass", &grass.width_max, 0.001F, grass.width_min,
                     world::kMaxGrassBladeSize, 3, kGrassWidthMaxWidget);
        float_widget("Colour Variation##grass", &grass.color_variation, 0.005F, 0.0F, 1.0F, 2,
                     kGrassColorVariationWidget);
        float_widget("Draw Distance (m)##grass", &grass.draw_distance, 0.5F,
                     kMinAuthoredGrassDrawDistance, world::kMaxGrassDrawDistance, 1,
                     kGrassDrawDistanceWidget);
        kit::hint("The grass grows from the terrain's layers; paint them to move it.");
    }

    if (context.plant_tool != nullptr) {
        draw_plant_brush_part(*context.plant_tool, vegetation, data_locked);
    }

    if (const kit::Scope types = kit::tree("Plant Types")) {
        for (std::uint32_t i = 0; i < vegetation.plant_types.size(); ++i) {
            world::PlantType& type = vegetation.plant_types[i];
            const int base = kPlantTypeWidgetBase + (kPlantTypeWidgetStride * static_cast<int>(i));
            const kit::Scope id = kit::ids(static_cast<int>(i));
            const std::size_t count = static_cast<std::size_t>(std::ranges::count_if(
                vegetation.instances,
                [i](const world::PlantInstance& instance) { return instance.plant_type == i; }));
            const std::string node = type.name + " (" + std::to_string(count) + " plants)###type";
            if (const kit::Scope type_part = kit::tree(node.c_str(), false)) {
                kit::text_muted(std::format("{} parts", type.parts.size()));
                float_widget("Draw Distance (m)", &type.draw_distance, 0.5F,
                             kMinAuthoredPlantDrawDistance, world::kMaxPlantDrawDistance, 1,
                             base + kPlantDrawDistance);
                checkbox("Cast Shadows", &type.cast_shadows);
                float_widget("Stiffness", &type.stiffness, 0.005F, 0.0F, 1.0F, 2,
                             base + kPlantStiffness);
                checkbox("Tree (trunk collides in Play)", &type.tree);
                if (type.tree) {
                    if (auto* box = std::get_if<physics::BoxShape>(&type.trunk.shape)) {
                        const world::Vegetation before = vegetation_settings(vegetation);
                        const bool edited = kit::drag3(
                            "Trunk Half Extents (m)", xyz(box->half_extents),
                            {.speed = 0.01F,
                             .limits = kit::Limits{kMinAuthoredTrunkSize, kMaxAuthoredTrunkSize},
                             .decimals = 2});
                        if (edited) {
                            clamp_vegetation_settings(vegetation);
                        }
                        track_vegetation_widget(registry, entity, history, base + kPlantTrunkSize,
                                                before);
                        changed |= edited;
                    } else if (auto* sphere =
                                   std::get_if<physics::SphereShape>(&type.trunk.shape)) {
                        float_widget("Trunk Radius (m)", &sphere->radius, 0.01F,
                                     kMinAuthoredTrunkSize, kMaxAuthoredTrunkSize, 2,
                                     base + kPlantTrunkSize);
                    }
                    const world::Vegetation before = vegetation_settings(vegetation);
                    const bool edited = kit::drag3(
                        "Trunk Centre (m)", xyz(type.trunk.center),
                        {.speed = 0.01F,
                         .limits = kit::Limits{-kMaxAuthoredTrunkSize, kMaxAuthoredTrunkSize},
                         .decimals = 2});
                    if (edited) {
                        clamp_vegetation_settings(vegetation);
                    }
                    track_vegetation_widget(registry, entity, history, base + kPlantTrunkCenter,
                                            before);
                    changed |= edited;
                }
                if (const kit::Scope rules_part = kit::tree("Scatter Rules")) {
                    world::PlantScatterRules& rules = type.scatter;
                    for (std::uint32_t layer = 0; layer < world::kTerrainLayerCount; ++layer) {
                        const std::string label =
                            std::string(kTerrainLayerNames.at(layer)) + " (per 100 m²)";
                        float_widget(label.c_str(), &rules.layer_density.at(layer), 0.1F, 0.0F,
                                     world::kMaxPlantDensity, 2,
                                     base + kPlantDensityBase + static_cast<int>(layer));
                    }
                    float_widget("Slope Min (deg)", &rules.slope_min_degrees, 0.1F, 0.0F, 90.0F, 1,
                                 base + kPlantSlopeMin);
                    float_widget("Slope Max (deg)", &rules.slope_max_degrees, 0.1F,
                                 rules.slope_min_degrees, 90.0F, 1, base + kPlantSlopeMax);
                    float_widget("Height Min", &rules.height_min, 0.002F, 0.0F, 1.0F, 3,
                                 base + kPlantHeightMin);
                    float_widget("Height Max", &rules.height_max, 0.002F, rules.height_min, 1.0F, 3,
                                 base + kPlantHeightMax);
                    float_widget("Scale Min", &rules.scale_min, 0.005F, world::kMinPlantScale,
                                 world::kMaxPlantScale, 2, base + kPlantScaleMin);
                    float_widget("Scale Max", &rules.scale_max, 0.005F, rules.scale_min,
                                 world::kMaxPlantScale, 2, base + kPlantScaleMax);
                    float_widget("Min Spacing (m)", &rules.min_spacing, 0.05F, 0.0F,
                                 world::kMaxPlantSpacing, 2, base + kPlantSpacing);
                    {
                        const world::Vegetation before = vegetation_settings(vegetation);
                        changed |= kit::number("Seed", rules.seed);
                        track_vegetation_widget(registry, entity, history, base + kPlantSeed,
                                                before);
                    }
                }
                {
                    const kit::Scope off = kit::disabled(data_locked);
                    if (kit::button("Scatter This Type")) {
                        action = {.kind = VegetationActionRequest::Kind::Scatter, .plant_type = i};
                    }
                    kit::same_line();
                    if (kit::button("Remove Type")) {
                        action = {.kind = VegetationActionRequest::Kind::RemoveType,
                                  .plant_type = i};
                    }
                }
            }
        }

        {
            const kit::Scope off = kit::disabled(data_locked);
            if (const kit::Scope list =
                    kit::combo("Add Plant Type", "From a model in the scene...")) {
                for (const PlantModelCandidate& candidate : plant_model_candidates(registry)) {
                    const kit::Scope id = kit::ids(static_cast<int>(candidate.entity.index));
                    if (kit::option(candidate.label)) {
                        action = {.kind = VegetationActionRequest::Kind::AddType,
                                  .model = candidate.entity};
                    }
                }
            }
            if (kit::button("Scatter All by Rules")) {
                action = {.kind = VegetationActionRequest::Kind::Scatter};
            }
        }
        kit::hint("A plant type draws like the model it was taken from (its meshes and "
                  "materials); Scatter replaces that type's plants over the terrain.");
    }

    {
        const kit::Scope off = kit::disabled(data_locked);
        if (kit::button("Remove Vegetation")) {
            action = {.kind = VegetationActionRequest::Kind::Remove};
        }
    }
    if (data_locked) {
        kit::hint(*context.vegetation_refusal);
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
        kit::paragraph(context.vegetation_status,
                       context.vegetation_status_ok ? kit::style().text : kit::style().warning);
    }
    return changed;
}

// The "Add Component" menu (ADR-0025 section 7, ADR-0028 section 4, ADR-0029 section 1, ADR-0035
// section 4, ADR-0037 section 7): Rigid Body, Collider > Box/Sphere, Character Controller, Camera,
// Terrain and Vegetation, each offered only while the entity does not have it (Terrain and
// Vegetation also only while the scene has none and outside Play).
void draw_add_component_menu(ecs::Registry& registry, ecs::Entity entity, EditHistory& history,
                             MaterialInspectorContext& context) {
    if (kit::button("Add Component")) {
        kit::open_popup("AddComponent");
    }
    const kit::Scope popup = kit::popup("AddComponent");
    if (!popup) {
        return;
    }
    if (kit::menu_item("Rigid Body", {.enabled = !registry.has<world::RigidBody>(entity)})) {
        static_cast<void>(add_rigid_body(registry, history, entity));
    }
    if (const kit::Scope menu = kit::menu("Collider", !registry.has<world::Collider>(entity))) {
        if (kit::menu_item("Box")) {
            static_cast<void>(
                add_collider(registry, context.assets, history, entity, ColliderShapeKind::Box));
        }
        if (kit::menu_item("Sphere")) {
            static_cast<void>(
                add_collider(registry, context.assets, history, entity, ColliderShapeKind::Sphere));
        }
    }
    if (kit::menu_item("Character Controller",
                       {.enabled = !registry.has<world::CharacterController>(entity)})) {
        static_cast<void>(add_character_controller(registry, history, entity));
    }
    if (kit::menu_item("Camera", {.enabled = !registry.has<world::Camera>(entity)})) {
        static_cast<void>(add_camera(registry, history, entity));
    }
    if (kit::menu_item("Terrain", {.enabled = !world::choose_terrain(registry).found &&
                                              !context.terrain_refusal.has_value()})) {
        const std::uint64_t pushes = history.pushes();
        const TerrainAuthoringResult result = add_terrain(registry, history, entity);
        log_terrain_result(result);
        context.report_terrain(result.ok, result.message);
        if (result.ok) {
            static_cast<void>(resnap_plants(registry, history, pushes));
        }
    }
    if (kit::menu_item("Vegetation", {.enabled = !world::choose_vegetation(registry).found &&
                                                 !context.vegetation_refusal.has_value()})) {
        const VegetationAuthoringResult result = add_vegetation(registry, history, entity);
        log_vegetation_result(result);
        context.report_vegetation(result.ok, result.message);
    }
}

// The name field's pending edit (see NameEditSession for the commit/discard rules).
NameEditSession g_name_edit;
bool g_name_requested = false; // edit_entity_name(), until the field is drawn

void draw_name_field(ecs::Registry& registry, EditHistory& history, ecs::Entity selected,
                     std::uint64_t scene_epoch) {
    NameEditSession& edit = g_name_edit;
    edit.sync_idle_buffer(registry, selected, scene_epoch);

    // A distinct identity per entity (index + generation): when the selection changes
    // while the field is active, the old widget's deactivation must not be delivered to
    // the new entity's freshly loaded buffer (it would commit the old text to it).
    // reconcile() commits the abandoned edit to the entity it was typed for.
    const std::string hint = unnamed_entity_label(selected);
    const kit::Scope id = kit::ids(static_cast<int>(selected.index));
    const kit::Scope reuse = kit::ids(static_cast<int>(selected.generation));
    if (std::exchange(g_name_requested, false)) {
        kit::focus_next();
    }
    kit::text_field("Name", {edit.buffer(), edit.capacity()}, hint.c_str());
    if (kit::item_activated()) {
        edit.mark_editing();
    }
    edit.settle(registry, history, kit::item_active());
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

void edit_entity_name() {
    g_name_requested = true;
}

void draw_inspector_panel(scene_io::Scene& current_scene, ecs::Entity selected,
                          std::uint64_t scene_epoch, EditHistory& history,
                          MaterialInspectorContext& materials,
                          const SceneSettingsContext& settings) {
    // A widget that was active and then not submitted (the selection moved on mid-drag) never
    // reports its deactivation: close its interaction once nothing is active any more.
    if (g_open_widget != kNoWidget && !kit::any_item_active()) {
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
    if (history.environment_edit_open() && !kit::any_item_active()) {
        history.end_environment_edit(); // the same for the scene's settings
    }
    g_name_edit.reconcile(current_scene.registry(), history, selected, scene_epoch);

    if (g_name_requested) {
        kit::focus_window(kInspectorWindow);
    }
    const kit::Scope window = kit::window(kInspectorWindow);

    if (!current_scene.registry().valid(selected)) {
        g_name_requested = false;
        if (window) {
            kit::text_muted("Scene settings");
            const kit::Scope fields = kit::label_room(kLabelRoom);
            draw_environment_section(current_scene, history, settings.catalog,
                                     settings.environment);
            draw_sky_section(current_scene, history);
            draw_fog_section(current_scene, history);
            draw_wind_section(current_scene, history);
        }
        return;
    }
    if (!window) {
        g_name_edit.settle(current_scene.registry(), history, false); // the field let go
        return;
    }

    const kit::Scope fields = kit::label_room(kLabelRoom);
    kit::text_muted("Entity " + std::to_string(selected.index));
    draw_name_field(current_scene.registry(), history, selected, scene_epoch);
    kit::separator();

    for (const auto& entry : component_inspector_registry()) {
        if (entry.has(current_scene.registry(), selected)) {
            if (kit::section(entry.name.c_str())) {
                // One ID scope per section: widgets of different sections may share a label
                // (the collider's and the character's "Radius (m)").
                const kit::Scope id = kit::ids(entry.name.c_str());
                entry.draw(current_scene.registry(), selected, history, materials);
            }
        }
    }

    kit::separator();
    draw_add_component_menu(current_scene.registry(), selected, history, materials);
}

} // namespace aurore::editor
