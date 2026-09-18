#pragma once

#include <aurore/ecs/components.hpp>
#include <aurore/ecs/entity.hpp>
#include <aurore/ecs/registry.hpp>

#include <functional>
#include <nlohmann/json.hpp>
#include <string>
#include <vector>

// nlohmann-json ADL customization points for Transform (M11, spec 0011
// R4) - defined in aurore::ecs (Transform's own namespace) so nlohmann's
// argument-dependent lookup finds them automatically wherever a
// `nlohmann::json j = transform;`/`transform = j.get<Transform>()`
// conversion is used. Hand-written, not generated - mirrors this
// project's existing per-type-code style (MaterialParams, LightData).
namespace aurore::ecs {

void to_json(nlohmann::json& j, const Transform& t);
void from_json(const nlohmann::json& j, Transform& t);

// MeshRenderer serialization (spec 0014-asset-pipeline-foundation T008,
// human-approved 2026-09-16 - closes M11/M13's long-documented gap):
// only `mesh` (the assets::AssetId, itself serialized via
// assets::to_json/from_json's hex-string form) and `first_index` are
// persisted. `material` is a non-owning MaterialInstance* with no
// asset-file representation yet (spec.md's non-goals) - a loaded
// MeshRenderer always gets `material = nullptr`, mirroring
// `attach_default_renderables`'s existing M11/M13 re-attachment
// pattern (the loading code, e.g. a sample/editor, must explicitly
// assign a real material afterward).
void to_json(nlohmann::json& j, const MeshRenderer& mesh_renderer);
void from_json(const nlohmann::json& j, MeshRenderer& mesh_renderer);

} // namespace aurore::ecs

namespace aurore::scene {

// A save function serializes one entity's component of a given type (if
// present) to JSON; a load function deserializes and emplaces it onto
// an entity; a has function reports whether an entity currently has
// this component. All three are small, explicit std::function adapters
// closing over each type's to_json/from_json/has<T> - not a
// reflection/introspection system (R4). Adding a new serializable
// component type means writing its to_json/from_json pair and
// appending one entry here.
using ComponentHasFn = std::function<bool(const ecs::Registry&, ecs::Entity)>;
using ComponentSaveFn = std::function<nlohmann::json(const ecs::Registry&, ecs::Entity)>;
using ComponentLoadFn = std::function<void(ecs::Registry&, ecs::Entity, const nlohmann::json&)>;

struct ComponentTypeEntry {
    std::string name;
    ComponentHasFn has;
    ComponentSaveFn save;
    ComponentLoadFn load;
};

// The explicit component-type registry Scene::save/load iterate over.
// Parent/Children/WorldTransform are deliberately NOT registered here -
// hierarchy is expressed structurally via "parent_ref" (plan.md's "Data
// layout"), and WorldTransform is derived/recomputed, never serialized.
// MeshRenderer is registered as of spec 0014-asset-pipeline-foundation
// T008 (M11/M13's previously-documented gap, closed now that
// assets::AssetId gives it something meaningful to serialize).
[[nodiscard]] const std::vector<ComponentTypeEntry>& component_registry();

} // namespace aurore::scene
