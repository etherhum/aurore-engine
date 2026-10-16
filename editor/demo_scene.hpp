#pragma once

#include <aurore/assets/asset_id.hpp>
#include <aurore/ecs/registry.hpp>

namespace aurore::editor {

// Editor-session demo content. DemoColor is never serialized, so every scene the editor builds
// or loads needs it re-attached.

// The initial demo scene only: gives every entity that has a Transform but no MeshRenderer a
// MeshRenderer for `cube_mesh`, and every entity without a DemoColor a default color. A loaded
// scene must NOT use this: its mesh-less entities (group nodes, an imported model's stem-named
// root, parents of multi-primitive nodes) are intentionally mesh-less (ADR-0019 section 3).
void attach_default_renderables(ecs::Registry& registry, assets::AssetId cube_mesh);

// After a scene load: re-attaches only the default DemoColor to entities that have a
// MeshRenderer but no DemoColor. Never adds or changes a MeshRenderer.
void attach_demo_colors(ecs::Registry& registry);

} // namespace aurore::editor
