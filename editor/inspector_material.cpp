#include <aurore/core/utf8.hpp>
#include <aurore/rhi/descriptor.hpp>
#include <aurore/world/components.hpp>

#include <array>
#include <cstddef>
#include <string>
#include <string_view>

#include "edit_history.hpp"
#include "inspector_fields.hpp"
#include "inspector_panel.hpp"
#include "inspector_sections.hpp"
#include "kit/input.hpp"
#include "kit/widgets.hpp"
#include "material_authoring.hpp"

namespace aurore::editor {

namespace {

constexpr float kMaxNormalScale = 4.0F;
constexpr float kNormalScaleSpeed = 0.01F;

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

} // namespace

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
            // Called after each widget. The edit goes to the resident material at once.
            const auto finish = [&](const char* label, bool edited) {
                const WidgetEdit edit = last_widget_edit(label, edited);
                if (edit.begins) {
                    history.begin_edit<assets::MaterialAsset>(registry, assigned, before);
                }
                if (edited) {
                    const AuthoringResult applied =
                        apply_material_values(context.assets, assigned, values);
                    if (!applied.ok) {
                        context.report(false, applied.message);
                    }
                }
                if (edit.ends) {
                    history.end_edit<assets::MaterialAsset>(registry);
                }
                changed |= edited;
            };
            const auto share = [&](const char* label, float& value) {
                finish(label, kit::slider(label, value, {.limits = kit::Limits{0.0F, 1.0F}}));
            };

            finish("Base Color Factor",
                   kit::color_edit("Base Color Factor", values.base_color_factor,
                                   kit::ColorNumbers::Bytes, true));
            share("Roughness", values.roughness_factor);
            share("Metallic", values.metallic_factor);
            finish("Normal Scale", kit::drag("Normal Scale", values.normal_scale,
                                             {.speed = kNormalScaleSpeed,
                                              .limits = kit::Limits{0.0F, kMaxNormalScale},
                                              .decimals = 2}));
            share("Occlusion Strength", values.occlusion_strength);

            // Foliage (ADR-0037 section 2): a cut-out alpha mask, both faces drawn, sun
            // transmission.
            bool masked = values.alpha_mode == assets::AlphaMode::Mask;
            const bool mask_edited = kit::checkbox("Alpha Mask", masked);
            values.alpha_mode = masked ? assets::AlphaMode::Mask : assets::AlphaMode::Opaque;
            finish("Alpha Mask", mask_edited);
            {
                const kit::Scope unmasked =
                    kit::disabled(values.alpha_mode != assets::AlphaMode::Mask);
                share("Alpha Cutoff", values.alpha_cutoff);
            }
            finish("Double Sided", kit::checkbox("Double Sided", values.double_sided));
            share("Translucency", values.translucency);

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

} // namespace aurore::editor
