#pragma once

// ImGui-free terrain sculpting and painting (ADR-0035 section 4, 0037:T003a and T003b): the brush
// settings and their falloff, the CPU ray march against the height field and one stroke of dabs
// with its dirty rectangle, recorded as one undo entry (heights for the sculpt brushes, layer
// weights for Paint). The editor's terrain tool mode feeds it the cursor ray of the viewport; the
// widgets and the pointer routing are not here.

#include <aurore/core/math.hpp>
#include <aurore/ecs/entity.hpp>
#include <aurore/ecs/terrain.hpp>
#include <aurore/scene/scene.hpp>

#include <array>
#include <cstdint>
#include <optional>
#include <vector>

#include "edit_history.hpp"
#include "placement.hpp"

namespace aurore::editor {

// The terrain tool's brushes: four sculpt the heights, Paint edits the layer weights (0037:T003b).
enum class SculptBrush : std::uint8_t { Raise, Lower, Smooth, Flatten, Paint };

inline constexpr std::array<const char*, 5> kSculptBrushNames = {"Raise", "Lower", "Smooth",
                                                                 "Flatten", "Paint"};

// Brush ranges: radius in meters, strength and falloff as fractions.
inline constexpr float kMinSculptRadius = 0.5F;
inline constexpr float kMaxSculptRadius = 256.0F;
inline constexpr float kMinSculptStrength = 0.01F;
inline constexpr float kMaxSculptStrength = 1.0F;
// Raise and Lower move the surface by strength x radius meters per second at the brush centre.
// Smooth and Flatten close the gap to their target by 1 - exp(-rate x strength x seconds), and
// Paint moves the painted layer's share towards 1 at the same rate.
inline constexpr float kSculptBlendRate = 10.0F;
// A dab never covers more time than this (a frame hitch does not make one huge dab).
inline constexpr float kMaxSculptDabSeconds = 0.1F;
// Dabs along a cursor move are at most this fraction of the radius apart, so a fast stroke stays
// continuous.
inline constexpr float kSculptDabSpacing = 0.25F;

// A terrain-local horizontal position in meters (the terrain is centred on its entity).
struct TerrainPoint {
    float x = 0.0F;
    float z = 0.0F;
};

struct SculptSettings {
    SculptBrush brush = SculptBrush::Raise;
    float radius = 8.0F;
    float strength = 0.5F;
    float falloff = 0.5F; // 0: hard edge, 1: smooth from the centre
    // The layer Paint raises (0 to ecs::kTerrainLayerCount - 1); the sculpt brushes ignore it.
    std::uint32_t layer = ecs::kTerrainGrassLayer;

    bool operator==(const SculptSettings&) const = default;
};

// Clamps every value into its range (a non-finite value takes the default, a layer out of range
// the default layer).
[[nodiscard]] SculptSettings clamp_sculpt_settings(SculptSettings settings) noexcept;

// The weights of one sample as layer shares (0037:T003b).
using TerrainLayerShares = std::array<double, ecs::kTerrainLayerCount>;

// A sample's bytes as shares summing to 1: each byte over their sum (all-zero bytes, which the
// loader never produces, read as the first layer alone).
[[nodiscard]] TerrainLayerShares
terrain_layer_shares(const std::array<std::uint8_t, ecs::kTerrainLayerCount>& bytes) noexcept;

// Renormalises shares into weight bytes summing to 255 (negative or non-finite shares count as 0;
// all-zero shares give the first layer alone): each share over their sum x 255, floored, and the
// missing units given to the largest remainders (lowest layer first on a tie).
[[nodiscard]] std::array<std::uint8_t, ecs::kTerrainLayerCount>
quantize_terrain_weights(const TerrainLayerShares& shares) noexcept;

// One paint step on a sample's shares: every share is scaled by (1 - amount) and the painted layer
// gains `amount` (in [0, 1]), so shares that summed to 1 still do and the layer tends to 1.
void paint_layer_shares(TerrainLayerShares& shares, std::uint32_t layer, double amount) noexcept;

// The brush weight at `distance` meters from its centre: 1 within (1 - falloff) x radius, then a
// smoothstep down to 0 at the radius, 0 beyond.
[[nodiscard]] float sculpt_falloff_weight(float distance, float radius, float falloff) noexcept;

// The surface height in meters at a terrain-local (x, z): the two triangles of the cell, split
// along its (x0, z0)-(x1, z1) diagonal like the drawn chunks and the collision. nullopt outside
// the terrain or for invalid data.
[[nodiscard]] std::optional<float> terrain_height_at(const ecs::Terrain& terrain, float local_x,
                                                     float local_z) noexcept;

struct TerrainHit {
    core::Vec3 world{0.0F};
    TerrainPoint local;    // terrain-local x and z
    float distance = 0.0F; // along the ray
};

// The first point where a ray (unit `direction`) going down through the surface meets the terrain
// at `translation`, within `max_distance`: a march of half-sample steps through the terrain's
// bounds, then a bisection. A ray that starts under the surface hits where it comes back down
// through it. nullopt for a miss, invalid data or a non-finite ray.
[[nodiscard]] std::optional<TerrainHit> raycast_terrain(const ecs::Terrain& terrain,
                                                        core::Vec3 translation, core::Vec3 origin,
                                                        core::Vec3 direction,
                                                        float max_distance) noexcept;

// One stroke on one terrain: dabs edit its heights (the sculpt brushes) or its layer weights
// (Paint) through a working copy (so small changes accumulate instead of rounding away), and
// finish() records the dirty rectangle's before and after samples as one undo entry. The terrain
// must keep its size during the stroke; a dab or a finish on a different sample count does nothing.
class TerrainSculptStroke {
public:
    // Precondition: `terrain` has valid data. Flatten levels to the height at `start` (local x, z).
    // Only the edited data is copied: the heights for a sculpt brush, the weights for Paint.
    TerrainSculptStroke(ecs::Entity entity, const ecs::Terrain& terrain, SculptSettings settings,
                        TerrainPoint start);

    // Dabs from the last position to `local` (the first call dabs at `local` only), spaced by
    // kSculptDabSpacing x radius, sharing `seconds` (clamped to kMaxSculptDabSeconds). Returns the
    // samples this call changed (empty when none).
    TerrainSampleRect stroke_to(ecs::Terrain& terrain, TerrainPoint local, float seconds);

    // Records the stroke into `history` (record_terrain_heights, or record_terrain_weights for
    // Paint) when it changed a sample; returns whether it did. The stroke is spent afterwards.
    bool finish(const ecs::Terrain& terrain, EditHistory& history);

    [[nodiscard]] ecs::Entity entity() const noexcept {
        return entity_;
    }
    [[nodiscard]] const SculptSettings& settings() const noexcept {
        return settings_;
    }
    // The union of every changed sample so far.
    [[nodiscard]] TerrainSampleRect dirty() const noexcept {
        return dirty_;
    }

private:
    TerrainSampleRect dab(ecs::Terrain& terrain, TerrainPoint local, float seconds);
    // Paint's dab over the samples [x0, x1] x [z0, z1] around the sample-space centre (cx, cz).
    TerrainSampleRect paint_dab(ecs::Terrain& terrain, float cx, float cz, std::uint32_t x0,
                                std::uint32_t z0, std::uint32_t x1, std::uint32_t z1,
                                float seconds);
    [[nodiscard]] bool matches(const ecs::Terrain& terrain) const noexcept;
    [[nodiscard]] bool painting() const noexcept {
        return settings_.brush == SculptBrush::Paint;
    }

    ecs::Entity entity_;
    std::uint32_t sample_count_ = 0;
    float spacing_ = 1.0F;
    float height_scale_ = 1.0F;
    SculptSettings settings_;
    double flatten_target_ = 0.0; // in 16-bit sample units
    // Working heights in 16-bit sample units, double so that a dab far below one unit still adds up
    // at any height (a float's step at 32768 is already 1/256 unit).
    std::vector<double> field_;
    std::vector<double> scratch_; // the field before a smoothing dab
    std::vector<std::uint16_t> original_;
    // Paint: the working layer shares (four per sample, float to halve their size on a large
    // terrain; a share's step is far below one byte's 1/255) and the weights before the stroke.
    std::vector<float> shares_;
    std::vector<std::uint8_t> original_weights_;
    std::optional<TerrainPoint> last_;
    TerrainSampleRect dirty_{};
    bool finished_ = false;
};

// The brush outline: `segments` + 1 world points of a closed circle of `radius` around `center`,
// following the surface slightly above it and clamped to the terrain's edge. Empty for invalid
// data or fewer than 3 segments.
inline constexpr int kTerrainBrushRingSegments = 48;
[[nodiscard]] std::vector<core::Vec3> terrain_brush_ring(const ecs::Terrain& terrain,
                                                         core::Vec3 translation,
                                                         TerrainPoint center, float radius,
                                                         int segments = kTerrainBrushRingSegments);

// Rays reach the terrain within this distance (meters).
inline constexpr float kTerrainToolRayRange = 20000.0F;

// The terrain tool mode (0037:T003a): its settings, edited in the Inspector, and the stroke in
// progress with the scene and history it started on (both must outlive it: the editor finishes
// the stroke before it replaces the scene, stops Play or replays the history).
struct TerrainToolState {
    bool active = false;
    SculptSettings settings;
    std::optional<TerrainSculptStroke> stroke;
    scene::Scene* stroke_scene = nullptr;
    EditHistory* stroke_history = nullptr;
};

// The end of a stroke: whether one was open, whether it recorded an undo entry and its brush (only
// a sculpt brush changes heights, which the collision follows).
struct TerrainStrokeEnd {
    bool ended = false;
    bool recorded = false;
    ecs::Entity entity = ecs::kNullEntity;
    TerrainSampleRect rect{};
    SculptSettings settings{};

    [[nodiscard]] bool heights_changed() const noexcept {
        return recorded && settings.brush != SculptBrush::Paint;
    }
};

// One frame of the tool's pointer.
struct TerrainToolFrame {
    std::optional<TerrainHit> hover; // where the ray meets the drawn terrain
    bool changed = false;            // the stroke changed heights or weights this frame
    TerrainStrokeEnd end;            // a stroke that ended this frame
};

// Ends the open stroke, recording it into the history it started with (nothing when none is open
// or its terrain is gone or resized).
TerrainStrokeEnd finish_terrain_stroke(TerrainToolState& state);

// Runs one frame of the tool on the scene's drawn terrain (scene::colliding_terrain): `ray` is the
// cursor ray over a view (nullopt off the image), `pressed` a fresh left press on the image,
// `down` the button still held since it. A press that hits the terrain while `state.active` starts
// a stroke on `scene` and `history`; every frame while it is held, the stroke dabs at the hit
// (`seconds` of brush time); a release, the tool turning off or the terrain going away ends it
// (finish_terrain_stroke). Another scene or history than the stroke's drops it unrecorded without
// touching them (they may be gone). A press that misses does nothing.
TerrainToolFrame update_terrain_tool(TerrainToolState& state, scene::Scene& scene,
                                     EditHistory& history, const std::optional<CursorRay>& ray,
                                     bool pressed, bool down, float seconds);

} // namespace aurore::editor
