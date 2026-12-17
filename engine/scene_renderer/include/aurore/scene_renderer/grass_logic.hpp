#pragma once

// The procedural ground grass, CPU side (ADR-0037 sections 1, 5 and 6, 0038:T003b): the renderer's
// grass input, the grass buffer's layout, the grass block of the VegetationParams record and the
// maths the shaders mirror (shaders/grass_generate.comp.slang, shaders/grass.vert.slang), so they
// are tested window-free.
//
// The grass is generated on the GPU every frame, with no stored data: one thread per cell of a
// world-anchored grid around the camera (grass_grid) places at most one blade at a hashed jitter in
// its cell, keeps it with the probability of the terrain's layer weights times the per-layer
// densities over the largest density, thins it with distance (grass_thinning; a thinned blade
// shrinks before it goes), culls it against the main view and appends it to the grass buffer's
// output, counting it in the one indirect draw. The blade's height, width, yaw, forward lean and
// colour come from the same cell hash, so they are stable frame to frame (the Ghost of Tsushima
// approach). The grass vertex stage builds each blade's curved strip from the blade record, bends
// it in the shared wind (wind_bend, as the plants) and pushes it away from the character's recent
// positions (grass_push, GrassTrail), which recover over kGrassRecoverySeconds.
//
// The grass buffer (one per terrain, recreated when the terrain's data changes) holds, at the byte
// offsets the record names: the indirect arguments (one DrawIndexedIndirect), the heights (uint16,
// two per uint32 word, row-major), the layer weights (RGBA8, one uint32 per sample) and the output
// (kMaxGrassBlades GrassBlade records).

#include <aurore/core/math.hpp>
#include <aurore/scene_renderer/scene_logic.hpp>
#include <aurore/scene_renderer/vegetation_logic.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace aurore::scene_renderer {

// Blades the output holds (a frame that would place more keeps the first ones the GPU appends).
inline constexpr std::uint32_t kMaxGrassBlades = 1U << 20U;
// The candidate grid has at most this many cells per side: a density and draw distance that would
// need more get larger cells (fewer, sparser blades).
inline constexpr std::uint32_t kMaxGrassGridSide = 2048;
// Threads per group side of the generation pass (8 x 8).
inline constexpr std::uint32_t kGrassGroupSide = 8;
// Thinning starts at this fraction of the draw distance and ends at the draw distance.
inline constexpr float kGrassThinStart = 0.25F;
// A blade with thinning value r (kept while the thinning t > r) shrinks over the last part of its
// range: height x saturate((t - r) / (1 - r) x this), so it is full while t = 1 and 0 when t = r.
inline constexpr float kGrassShrinkSharpness = 3.0F;
// The tip's largest forward curl, as a fraction of the blade's height.
inline constexpr float kGrassMaxLean = 0.35F;
// The blades bend in the wind as fully flexible plants (wind_bend's flexibility).
inline constexpr float kGrassFlexibility = 1.0F;
// The character's pushers: at most this many, the character's position now and its trail.
inline constexpr std::uint32_t kMaxGrassPushers = 8;
// A blade within the pusher's radius is pushed fully; the push falls to 0 this far beyond it (m).
inline constexpr float kGrassPushFalloff = 0.6F;
// A fully pushed blade's tip moves this fraction of its height outward (its length kept).
inline constexpr float kGrassPushAmount = 0.9F;
// The trail keeps one position per interval, each recovering (its strength falling from 1 to 0)
// over kGrassRecoverySeconds; the interval lets the kept samples span the recovery.
inline constexpr double kGrassRecoverySeconds = 1.0;
inline constexpr double kGrassTrailInterval =
    kGrassRecoverySeconds / static_cast<double>(kMaxGrassPushers - 1);
// The blade strip: three rows (bottom, a third, two thirds) of two vertices and the tip; five
// triangles.
inline constexpr std::uint32_t kGrassBladeVertexCount = 7;
inline constexpr std::uint32_t kGrassBladeIndexCount = 15;
// The grass casts the sun's shadows (0038:T005b) from the blades the main view keeps, culled with
// their bounding spheres grown by a margin so blades just outside the view still cast into it: the
// horizontal length of the tallest blade's shadow, at most this (m; a sun lower than about 9
// degrees casts longer grass shadows, which are cut at the view's edges).
inline constexpr float kGrassMaxShadowMargin = 4.0F;
// VegetationParams::flags bit 1: there is grass to generate and draw.
inline constexpr std::uint32_t kVegetationFlagGrass = 2U;

// One pusher: a horizontal position (m), the radius within which blades are fully pushed and the
// strength in [0, 1] (1 now, falling while it recovers).
struct GrassPusher {
    float x = 0.0F;
    float z = 0.0F;
    float radius = 0.0F;
    float strength = 0.0F;
};

// The scene's grass for one frame: the drawn terrain's data (spans not retained past begin_frame;
// the caller bumps `terrain_revision` whenever the heights, the weights or the terrain's shape or
// position change), the grass settings (world::GrassSettings), the material the blades shade with
// and the character's pushers (empty outside Play).
struct GrassInput {
    std::span<const std::uint16_t> heights; // sample_count^2, row-major (z then x)
    std::span<const std::uint8_t> weights;  // sample_count^2 x 4 (RGBA8), or empty
    std::uint32_t sample_count = 0;
    float spacing = 0.0F;
    float height_scale = 0.0F;
    core::Vec3 translation{0.0F}; // the terrain's centre (world::Terrain is centred on it)
    std::uint64_t terrain_revision = 0;
    std::array<float, 4> layer_density{0.0F, 0.0F, 0.0F, 0.0F}; // blades per m²
    float height_min = 0.25F;
    float height_max = 0.6F;
    float width_min = 0.02F;
    float width_max = 0.05F;
    float color_variation = 0.2F;
    float draw_distance = 60.0F;
    std::uint32_t material_index = 0;
    std::uint32_t bindless_texture_index = kNoTexture;
    std::span<const GrassPusher> pushers;
};

// One generated blade (32 B): its base on the terrain, its height and width (m), its yaw (rad
// about +y: the blade faces (cos yaw, 0, sin yaw)), the terrain normal (pack_grass_normal) and its
// variation word (bits 0-7: lean, 8-15: colour, unorm8).
struct GrassBlade {
    float position[3];
    float height;
    float width;
    float yaw;
    std::uint32_t normal;
    std::uint32_t variation;
};
static_assert(sizeof(GrassBlade) == 32);

// Why a grass input cannot be drawn ("" when it can): no terrain data (fewer than 2 samples, a
// height or weight span of the wrong size), a non-finite or non-positive spacing, height scale or
// draw distance, a non-finite translation, a density outside [0, 400] or all densities 0, a blade
// range that is not 0 < min <= max, no texture index (kNoTexture: the lit fragment stage samples
// it), or more pushers than kMaxGrassPushers.
[[nodiscard]] std::string grass_input_error(const GrassInput& input);

// The grid's cell size (m): one cell per blade at the largest density, made larger when the draw
// distance would need more than kMaxGrassGridSide cells per side. Precondition: a drawable input.
[[nodiscard]] float grass_cell_size(const GrassInput& input) noexcept;

// The cells to generate this frame: the cells whose squares meet the camera's draw-distance square,
// clipped to the terrain's extent (empty counts when they do not meet).
struct GrassGrid {
    std::int32_t origin_x = 0; // world cell index (cell x covers [x, x + 1) x cell size)
    std::int32_t origin_z = 0;
    std::uint32_t count_x = 0;
    std::uint32_t count_z = 0;
};
[[nodiscard]] GrassGrid grass_grid(const GrassInput& input, float cell_size,
                                   core::Vec3 camera_position) noexcept;

struct GrassBufferLayout {
    std::uint32_t args_offset = 0;
    std::uint32_t heights_offset = 0;
    std::uint32_t weights_offset = 0;
    std::uint32_t output_offset = 0;
    std::uint64_t total_size = 0;         // including the output
    std::vector<std::byte> initial_bytes; // [0, output_offset): the zeroed arguments and the data
};

// The layout and initial bytes of a drawable input's terrain data.
[[nodiscard]] GrassBufferLayout build_grass_buffer(const GrassInput& input);

// Writes the grass block of `params` (and sets kVegetationFlagGrass) for a drawable input and its
// buffer, the camera at `camera_position`: the densities, blade ranges, terrain placement, cell
// size, grid, offsets, pushers and the view culling's `shadow_margin` (grass_shadow_margin; 0
// when the grass casts no shadow this frame).
void fill_grass_params(VegetationParams& params, const GrassInput& input,
                       const GrassBufferLayout& layout, core::Vec3 camera_position,
                       float shadow_margin) noexcept;

// The margin (m) by which the grass view culling grows each blade's sphere so that the blades
// whose shadows fall into the view are generated: the horizontal length of the shadow of a blade
// `height_max` tall under a sun shining along `sun_direction` (the direction the light travels),
// at most kGrassMaxShadowMargin; 0 for a sun at or below the horizon or a non-finite input.
[[nodiscard]] float grass_shadow_margin(float height_max, core::Vec3 sun_direction) noexcept;

// The thinning at a horizontal camera distance: 1 nearer than kGrassThinStart x draw_distance, 0
// at and past it, linear in between.
[[nodiscard]] float grass_thinning(float distance, float draw_distance) noexcept;

// The terrain under a world (x, z), read from the record's placement and the buffer's data as the
// shader does (the triangle-split height and plane normal of world::terrain_surface_at, the
// bilinear weights in [0, 1]); nullopt outside the terrain.
struct GrassGround {
    float height = 0.0F; // world height
    core::Vec3 normal{0.0F, 1.0F, 0.0F};
    std::array<float, 4> weights{0.0F, 0.0F, 0.0F, 0.0F};
};
[[nodiscard]] std::optional<GrassGround> grass_ground(const VegetationParams& params,
                                                      std::span<const std::uint16_t> heights,
                                                      std::span<const std::uint8_t> weights,
                                                      float x, float z) noexcept;

// The blade of grid cell (cell_x, cell_z), as the generation pass places it (the shader's twin),
// or nullopt when the cell has none: outside the terrain, not kept by its density or thinning, or
// (with `cull`) outside the main view, its sphere grown by the record's grass_shadow_margin.
[[nodiscard]] std::optional<GrassBlade> grass_blade(const VegetationParams& params,
                                                    std::span<const std::uint16_t> heights,
                                                    std::span<const std::uint8_t> weights,
                                                    std::int32_t cell_x, std::int32_t cell_z,
                                                    bool cull) noexcept;

// The blade's unbent vertex at height fraction `t` in [0, 1] and side `side` in [-1, 1]: up the
// blade, curling forward with its lean (quadratically), the width tapering to the tip.
[[nodiscard]] core::Vec3 grass_blade_vertex(const GrassBlade& blade, float t, float side) noexcept;

// The pushed position of a grass vertex (`base` its blade's base): each pusher moves it outward,
// fully within its radius and falling to 0 kGrassPushFalloff beyond, more the higher the vertex,
// scaled by its strength; the pushes add (their sum capped at 1) and the vertex keeps its distance
// to the base. No pusher, or a vertex at or below the base, does not move.
[[nodiscard]] core::Vec3 grass_push(core::Vec3 position, core::Vec3 base,
                                    std::span<const GrassPusher> pushers) noexcept;

// The terrain normal packed as two snorm16 (x low, z high; y is rebuilt as the positive root).
[[nodiscard]] std::uint32_t pack_grass_normal(core::Vec3 normal) noexcept;
[[nodiscard]] core::Vec3 unpack_grass_normal(std::uint32_t word) noexcept;

// The blade strip's vertex stream (height fraction, side) and its index list.
[[nodiscard]] std::array<float, kGrassBladeVertexCount * 2> grass_blade_vertices() noexcept;
[[nodiscard]] std::array<std::uint32_t, kGrassBladeIndexCount> grass_blade_indices() noexcept;

// The character's trail on the Play clock: record() each frame with its horizontal position and
// capsule radius keeps one sample per kGrassTrailInterval (the latest kMaxGrassPushers - 1);
// pushers() gives the current position at strength 1 and each sample at 1 - its age over
// kGrassRecoverySeconds (recovered samples dropped). A clock that goes back resets the trail.
// Pause keeps the clock, so the pushers hold; reset() (Stop, no character) clears it.
class GrassTrail {
public:
    void record(float x, float z, float radius, double time_seconds);
    [[nodiscard]] std::vector<GrassPusher> pushers(double time_seconds) const;
    void reset() noexcept;
    [[nodiscard]] bool empty() const noexcept {
        return !has_current_;
    }

private:
    struct Sample {
        float x;
        float z;
        float radius;
        double time;
    };
    std::vector<Sample> samples_; // oldest first, at most kMaxGrassPushers - 1
    Sample current_{};
    bool has_current_ = false;
};

} // namespace aurore::scene_renderer
