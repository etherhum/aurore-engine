#pragma once

#include <aurore/ecs/entity.hpp>
#include <aurore/ecs/registry.hpp>
#include <aurore/world/animator.hpp>
#include <aurore/world/components.hpp>
#include <aurore/world/vegetation_data.hpp>

#include <expected>
#include <functional>
#include <nlohmann/json.hpp>
#include <string>
#include <vector>

// nlohmann-json ADL customization points for Transform (M11, spec 0011
// R4) - defined in aurore::world (Transform's own namespace) so nlohmann's
// argument-dependent lookup finds them automatically wherever a
// `nlohmann::json j = transform;`/`transform = j.get<Transform>()`
// conversion is used. Hand-written, not generated - mirrors this
// project's existing per-type-code style (MaterialParams, LightData).
namespace aurore::world {

void to_json(nlohmann::json& j, const Transform& t);
void from_json(const nlohmann::json& j, Transform& t);

// MeshRenderer serialization (spec 0014-asset-pipeline-foundation T008,
// human-approved 2026-09-16 - closes M11/M13's long-documented gap):
// `mesh` (the core::AssetId, itself serialized via
// core::to_json/from_json's hex-string form) and `first_index` are
// persisted. The material is a separate optional component (MaterialRef, below).
void to_json(nlohmann::json& j, const MeshRenderer& mesh_renderer);
void from_json(const nlohmann::json& j, MeshRenderer& mesh_renderer);

// Light serialization (0021:T003, ADR-0020 section 5, the optional additive "Light" entry of
// ADR-0009's amendment): {"type": "directional"|"point"|"spot", "color": [r,g,b], "intensity": f,
// "range": f, "cast_shadows": b} and, since scene version 10 (ADR-0058), "inner_angle_degrees",
// "outer_angle_degrees" and "fog_strength". to_json writes every key for every type.
void to_json(nlohmann::json& j, const Light& light);

// Tolerant parse: a missing key takes default_light(type)'s value (a missing "type" is
// directional); the first unusable value returns its description instead of a Light. Unusable:
// not an object, an unknown or non-string "type", a "color" that is not three finite
// non-negative numbers, a non-finite or negative "intensity" or "fog_strength", a non-finite
// "range" (that of a point light or a spot must also be positive; a directional light's is
// ignored), a non-boolean "cast_shadows", an outer angle that is not between 0 and 180 degrees, an
// inner angle that is negative or above the outer one. Never throws.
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

// RigidBody serialization (0026:T002a, ADR-0025 section 2, the optional additive "RigidBody" entry
// of ADR-0009's amendment): {"motion_type": "static"|"kinematic"|"dynamic", "mass": f,
// "friction": f, "restitution": f}. to_json writes every key; no runtime body id is ever written.
void to_json(nlohmann::json& j, const RigidBody& rigid_body);

// Tolerant parse: "motion_type" is required, a missing optional key takes the RigidBody default and
// an unknown key is ignored; the first unusable value returns its description instead of a
// RigidBody. Unusable: not an object, a missing, non-string or unknown "motion_type", a non-number
// or non-finite (as a float) value, a non-positive "mass" (for every motion type), a negative
// "friction", a "restitution" outside [0, 1]. Never throws.
[[nodiscard]] std::expected<RigidBody, std::string> rigid_body_from_json(const nlohmann::json& j);

// Collider serialization (0026:T002a, ADR-0025 section 2, the optional additive "Collider" entry):
// {"shape": "box"|"sphere", "center": [x, y, z], "half_extents": [x, y, z] (box) or "radius": f
// (sphere)}, meters. to_json writes the shape, the centre and the shape's own dimension only.
void to_json(nlohmann::json& j, const Collider& collider);

// Tolerant parse: "shape" is required, a missing "center" is 0 and a missing dimension is the shape
// default (0.5 m); an unknown key (including the other shape's dimension) is ignored; the first
// unusable value returns its description instead of a Collider. Unusable: not an object, a
// missing, non-string or unknown "shape", a "center" or "half_extents" that is not three finite
// numbers, a non-positive half extent or radius, a non-number or non-finite "radius". Never throws.
[[nodiscard]] std::expected<Collider, std::string> collider_from_json(const nlohmann::json& j);

// CharacterController serialization (0031:T002, ADR-0028 section 4, the optional additive
// "CharacterController" entry): {"radius", "height", "walk_speed", "run_speed", "acceleration",
// "jump_height", "max_slope_degrees", "step_height"}, meters, seconds and degrees. to_json writes
// every key.
void to_json(nlohmann::json& j, const CharacterController& controller);

// Tolerant parse: a missing key takes the CharacterController default and an unknown key is
// ignored; the first unusable value returns its description instead of a CharacterController.
// Unusable: not an object, a non-number or non-finite (as a float) value, or a value outside
// world::valid_character_controller's ranges. Never throws.
[[nodiscard]] std::expected<CharacterController, std::string>
character_controller_from_json(const nlohmann::json& j);

// Camera serialization (0032:T001a, ADR-0029 section 1, the optional additive "Camera" entry):
// {"fov_degrees", "near", "far", "distance", "pivot_height", "min_pitch_degrees",
// "max_pitch_degrees", "sensitivity", "follow_damping", "collision_radius"}. to_json writes every
// key; no runtime camera state (yaw, pitch, pivot, boom) is ever written.
void to_json(nlohmann::json& j, const Camera& camera);

// Tolerant parse: a missing key takes the Camera default and an unknown key is ignored; the first
// unusable value returns its description instead of a Camera. Unusable: not an object, a
// non-number or non-finite (as a float) value, or a value outside world::valid_camera's ranges
// (checked on the merged values, so a given "near" is checked against the default "far"). Never
// throws.
[[nodiscard]] std::expected<Camera, std::string> camera_from_json(const nlohmann::json& j);

// Animator serialization (ADR-0057, the optional "Animator" entry of scene format version 9): the
// name of a clip for each of kAnimatorRoles, "" for none. to_json writes every key.
void to_json(nlohmann::json& j, const Animator& animator);

// Tolerant parse: a missing key is a role without a clip and an unknown key is ignored. Unusable:
// not an object, or a value that is not a string. Never throws.
[[nodiscard]] std::expected<Animator, std::string> animator_from_json(const nlohmann::json& j);

// Terrain serialization (0037:T001, ADR-0035 section 5, the optional additive "Terrain" entry of
// scene format version 4): {"sample_count", "spacing", "height_scale", "layers": [4 x
// {"base_color", "normal", "roughness", "height" (asset UUIDs, absent for none), "tiling_meters",
// "blend_contrast", "triplanar"}], "rules": {...}, "generator": {...}, "heights", "weights"}. This
// is the in-memory form the component registry, Play's copy and the undo snapshots carry: the
// data are JSON binary values (never written to text). Scene::save replaces them with the
// "heights_file" and "weights_file" names of the sidecar files it writes, and Scene::load reads
// those files back into this form before the registry loads it.
void to_json(nlohmann::json& j, const Terrain& terrain);

// Tolerant parse: a missing setting takes the Terrain default and an unknown key is ignored; the
// first unusable value returns its description instead of a Terrain. Unusable: not an object, a
// value of the wrong type, a "layers" that is not an array of kTerrainLayerCount objects, an asset
// id that is not a canonical UUID, settings that world::validate_terrain_settings refuses, missing
// or non-binary "heights"/"weights", or data of the wrong size (world::validate_terrain). Never
// throws.
[[nodiscard]] std::expected<Terrain, std::string> terrain_from_json(const nlohmann::json& j);

// Vegetation serialization (0038:T002, ADR-0037 section 7, the optional additive "Vegetation" entry
// of scene format version 5): {"plant_types": [{"name", "mesh" (asset UUID, absent for none),
// "parts": [{"first_index", "material" (absent for none), "position", "rotation" [w, x, y, z],
// "scale"}], "draw_distance", "cast_shadows", "stiffness", "tree", "trunk" (a Collider entry),
// "scatter": {"layer_density": [4], "slope_min_degrees", "slope_max_degrees", "height_min",
// "height_max", "scale_min", "scale_max", "min_spacing", "seed"}}], "grass": {"enabled",
// "layer_density": [4], "height_min", "height_max", "width_min", "width_max", "color_variation",
// "draw_distance"}, "instances"}. As the terrain's, this is the in-memory form: "instances" is a
// JSON binary value holding the `.veg` file's bytes (scene_io::encode_vegetation_instances), which
// Scene::save writes to the sidecar file named by "instances_file" and Scene::load reads back.
void to_json(nlohmann::json& j, const Vegetation& vegetation);
// Tolerant parse: a missing setting takes its default and an unknown key is ignored; the first
// unusable value returns its description instead of a Vegetation. Unusable: not an object, a value
// of the wrong type, an asset id that is not a canonical UUID, a trunk that collider_from_json
// refuses, missing or non-binary "instances", bytes scene_io::decode_vegetation_instances refuses,
// or data world::validate_vegetation refuses. Never throws.
[[nodiscard]] std::expected<Vegetation, std::string> vegetation_from_json(const nlohmann::json& j);

} // namespace aurore::world

namespace aurore::scene_io {

// A save function serializes one entity's component of a given type (if
// present) to JSON; a load function deserializes and emplaces it onto
// an entity; a has function reports whether an entity currently has
// this component. All three are small, explicit std::function adapters
// closing over each type's to_json/from_json/has<T> - not a
// reflection/introspection system (R4). Adding a new serializable
// component type means writing its to_json/from_json pair, a builder
// beside the others in component_serialization.cpp (strict or tolerant),
// and appending its entry to the registry.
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
// T008. The optional Name, Light, MaterialRef, RigidBody, Collider, CharacterController and Camera
// entries follow it in this order, then Terrain (0037:T001), Vegetation (0038:T002) and
// Animator (0054:T004): twelve.
[[nodiscard]] const std::vector<ComponentTypeEntry>& component_registry();

} // namespace aurore::scene_io
