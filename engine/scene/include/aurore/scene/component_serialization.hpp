#pragma once

#include <aurore/ecs/components.hpp>
#include <aurore/ecs/entity.hpp>
#include <aurore/ecs/registry.hpp>

#include <expected>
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
// `mesh` (the assets::AssetId, itself serialized via
// assets::to_json/from_json's hex-string form) and `first_index` are
// persisted. The material is a separate optional component (MaterialRef, below).
void to_json(nlohmann::json& j, const MeshRenderer& mesh_renderer);
void from_json(const nlohmann::json& j, MeshRenderer& mesh_renderer);

// Light serialization (0021:T003, ADR-0020 section 5, the optional additive "Light" entry of
// ADR-0009's amendment): {"type": "directional"|"point", "color": [r,g,b], "intensity": f,
// "range": f, "cast_shadows": b}. to_json writes every key.
void to_json(nlohmann::json& j, const Light& light);

// Tolerant parse: a missing key takes default_light(type)'s value (a missing "type" is
// directional); the first unusable value returns its description instead of a Light. Unusable:
// not an object, an unknown or non-string "type", a "color" that is not three finite
// non-negative numbers, a non-finite or negative "intensity", a non-finite "range" (a point light's
// must also be positive; a directional light's is ignored), a non-boolean "cast_shadows". Never
// throws.
[[nodiscard]] std::expected<Light, std::string> light_from_json(const nlohmann::json& j);

// MaterialRef serialization (0022:T004, ADR-0021 section 6, the optional additive "MaterialRef"
// entry of ADR-0009's amendment): {"material": "<asset uuid>"}. Only the stable asset id is
// written; no runtime pointer, slot or index ever is.
void to_json(nlohmann::json& j, const MaterialRef& ref);

// Tolerant parse: an unknown key is ignored; the first unusable value returns its description
// instead of a MaterialRef. Unusable: not an object, a missing, non-string or malformed
// "material", or the null id (an entity references no material by omitting the component).
// Never throws.
[[nodiscard]] std::expected<MaterialRef, std::string>
material_ref_from_json(const nlohmann::json& j);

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
// T008. The optional Name, Light and MaterialRef entries follow it in this order (the registry
// has five entries).
[[nodiscard]] const std::vector<ComponentTypeEntry>& component_registry();

} // namespace aurore::scene
