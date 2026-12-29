#pragma once

// Scene format versions and their migrations (ADR-0009 as amended by ADR-0033 section 6,
// 0035:T001b, ADR-0034 section 7, 0036:T001a, ADR-0035 section 5, 0037:T001, ADR-0037 section 7,
// 0038:T002, ADR-0040 Decision 4, 0042:T001, ADR-0055 Decision 8, 0052:T002, ADR-0056 Decision 7,
// 0053:T001, ADR-0057 Decision 8, 0054:T004, ADR-0058 Decision 8, 0025:T001, and ADR-0059
// Decision 7, 0055:T001). Scene::load migrates an older document in memory with these pure
// functions before reading it; Scene::save always writes kSceneFileVersion. A later version adds
// one more version N to N + 1 function and chains it here; an existing function is never edited.

#include <nlohmann/json.hpp>

namespace aurore::scene_io {

// The version Scene::save writes and the newest Scene::load reads.
inline constexpr int kSceneFileVersion = 11;
// The oldest version Scene::load still reads (through the migrations).
inline constexpr int kOldestSceneFileVersion = 1;

// Version 1 (relative light units) to version 2 (physical units, ADR-0033 sections 5 and 6):
// every entity's `Light` intensity and the `environment` intensity that are numbers are multiplied
// by core::kRelativeIntensityScale, an `exposure` entry {"ev100": 15} is added and the version
// becomes 2, so the exposure cancels the factor and the scene renders as before. An absent
// intensity stays absent (version 2's defaults are version 1's times the same factor); a value
// that is not a number is left for the loader to refuse as before. A root `sky` key, which a
// version 1 reader ignored, is dropped, and any `exposure` key is replaced. Nothing else changes.
// `document` must be a version 1 scene object; anything else throws std::invalid_argument.
[[nodiscard]] nlohmann::json migrate_scene_v1_to_v2(nlohmann::json document);

// Version 2 to version 3 (the optional `fog` root entry, ADR-0034 section 7): the identity on the
// scene (a version 2 scene has no fog), so only the version becomes 3. A root `fog` key, which a
// version 2 reader ignored, is dropped so it does not turn the fog on now. Nothing else changes.
// `document` must be a version 2 scene object; anything else throws std::invalid_argument.
[[nodiscard]] nlohmann::json migrate_scene_v2_to_v3(nlohmann::json document);

// Version 3 to version 4 (the optional per-entity `Terrain` entry with its sidecar files,
// ADR-0035 section 5, 0037:T001): the identity on the scene (a version 3 scene has no terrain), so
// only the version becomes 4. A stray `Terrain` component entry, which a version 3 reader ignored,
// is dropped so it does not create a terrain now. Nothing else changes. `document` must be a
// version 3 scene object; anything else throws std::invalid_argument.
[[nodiscard]] nlohmann::json migrate_scene_v3_to_v4(nlohmann::json document);

// Version 4 to version 5 (the root `wind` and the optional per-entity `Vegetation` entry with its
// `.veg` sidecar, ADR-0037 sections 5 and 7, 0038:T002): the fog's `wind` (its noise drift) moves
// into a new root `wind` object as its `velocity`, with a gustiness of 0, so the fog drifts exactly
// as before. Without a fog, or a fog without a wind, the velocity is the version 4 fog default
// (world::WindSettings' default). A fog whose `wind` a version 4 reader refused (not three finite
// numbers) made that reader drop the whole fog, so the migration drops it too. Any root `wind` and
// any stray `Vegetation` component entry, which a version 4 reader ignored, are replaced or
// dropped. Nothing else changes. `document` must be a version 4 scene object; anything else throws
// std::invalid_argument.
[[nodiscard]] nlohmann::json migrate_scene_v4_to_v5(nlohmann::json document);

// Version 5 to 6 (ADR-0040 Decision 4): assign reproducible, nonzero GUIDs in file order.
// Version 5 ignored any "guid" key. Its contents cannot affect the generated identities.
[[nodiscard]] nlohmann::json migrate_scene_v5_to_v6(nlohmann::json document);

// Version 6 to 7 (the optional root entries `clouds` and `weather`, ADR-0055 Decision 8): only the
// version changes. Root keys of these names, which a version 6 reader ignored, are dropped.
// `document` must be a version 6 scene object; anything else throws std::invalid_argument.
[[nodiscard]] nlohmann::json migrate_scene_v6_to_v7(nlohmann::json document);

// Version 7 to 8 (the optional entry `particles` in the scene and in each weather state, ADR-0056
// Decision 7): only the version changes, so every amount is 0. Keys of this name in these places,
// which a version 7 reader ignored, are dropped. `document` must be a version 7 scene object;
// anything else throws std::invalid_argument.
[[nodiscard]] nlohmann::json migrate_scene_v7_to_v8(nlohmann::json document);

// Version 8 to 9 (the optional per-entity `Animator` entry, and `run_speed` and `acceleration` of
// the `CharacterController`, ADR-0057 Decision 8): a character runs as fast as it walks and reaches
// its speed at once, so it moves as before. Keys of these names, which a version 8 reader ignored,
// are dropped or replaced. `document` must be a version 8 scene object; anything else throws
// std::invalid_argument.
[[nodiscard]] nlohmann::json migrate_scene_v8_to_v9(nlohmann::json document);

// Version 9 to 10 (the light type `spot`, and `inner_angle_degrees`, `outer_angle_degrees` and
// `fog_strength` of every `Light`, ADR-0058 Decision 8): only the version changes, so every light
// takes the defaults of the new values. Keys of these names, which a version 9 reader ignored, are
// dropped, and so is a `Light` of the type `spot`, which it refused. `document` must be a version 9
// scene object; anything else throws std::invalid_argument.
[[nodiscard]] nlohmann::json migrate_scene_v9_to_v10(nlohmann::json document);

// Version 10 to 11 (the optional root entry `time_of_day`, and the values of the adaptive exposure
// in `exposure`, ADR-0059 Decision 7): only the version changes, so the sun stands still and the
// exposure is fixed. Keys of these names, which a version 10 reader ignored, are dropped.
// `document` must be a version 10 scene object; anything else throws std::invalid_argument.
[[nodiscard]] nlohmann::json migrate_scene_v10_to_v11(nlohmann::json document);

// Brings a document of any readable version (kOldestSceneFileVersion to kSceneFileVersion) to
// kSceneFileVersion through the chained migrations; a current document is returned unchanged. A
// missing, non-integer, older or newer version throws std::invalid_argument.
[[nodiscard]] nlohmann::json migrate_scene_document(nlohmann::json document);

} // namespace aurore::scene_io
