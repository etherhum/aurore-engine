#pragma once

// Scene format versions and their migrations (ADR-0009 as amended by ADR-0033 section 6,
// 0035:T001b, ADR-0034 section 7, 0036:T001a, and ADR-0035 section 5, 0037:T001). Scene::load
// migrates an older document in memory with these pure functions before reading it; Scene::save
// always writes kSceneFileVersion. A later version adds one more version N to N + 1 function and
// chains it here; an existing function is never edited.

#include <nlohmann/json.hpp>

namespace aurore::scene {

// The version Scene::save writes and the newest Scene::load reads.
inline constexpr int kSceneFileVersion = 4;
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

// Brings a document of any readable version (kOldestSceneFileVersion to kSceneFileVersion) to
// kSceneFileVersion through the chained migrations; a current document is returned unchanged. A
// missing, non-integer, older or newer version throws std::invalid_argument.
[[nodiscard]] nlohmann::json migrate_scene_document(nlohmann::json document);

} // namespace aurore::scene
