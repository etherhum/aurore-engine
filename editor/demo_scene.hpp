#pragma once

#include <aurore/core/asset_id.hpp>
#include <aurore/core/light_units.hpp>
#include <aurore/ecs/registry.hpp>
#include <aurore/scene_io/scene.hpp>

namespace aurore::editor {

// Editor-session demo content. DemoColor is never serialized, so every scene the editor builds
// or loads needs it re-attached.

// The initial demo scene only: gives every entity that has a Transform but no MeshRenderer a
// MeshRenderer for `cube_mesh`, and every entity without a DemoColor a default color. A loaded
// scene must NOT use this: its mesh-less entities (group nodes, an imported model's stem-named
// root, parents of multi-primitive nodes) are intentionally mesh-less (ADR-0019 section 3).
void attach_default_renderables(ecs::Registry& registry, core::AssetId cube_mesh);

// After a scene load: re-attaches only the default DemoColor to entities that have a
// MeshRenderer but no DemoColor. Never adds or changes a MeshRenderer.
void attach_demo_colors(ecs::Registry& registry);

// The initial demo scene's sun (ADR-0020 section 5): a real root entity named "Sun" carrying a
// directional Light and a Transform whose world -Z axis points obliquely downward, so the
// Renderer tab shows lit meshes on launch. Created like the rest of the demo build (not an
// undoable edit) and never added to a loaded scene. The intensity is the retired pbr_demo sample's
// sun (3.0 K lux at the default exposure), brighter than the Light component's fresh-light default
// because the demo has no point lights.
inline constexpr float kDemoSunIntensity = 3.0F * core::kRelativeIntensityScale; // lux
ecs::Entity create_demo_sun(scene_io::Scene& current_scene);

} // namespace aurore::editor
