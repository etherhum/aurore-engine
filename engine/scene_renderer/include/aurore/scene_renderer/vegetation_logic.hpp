#pragma once

// GPU-driven vegetation, CPU side (ADR-0037 sections 3 and 8, 0038:T003): the renderer's input,
// the VegetationParams record at set 0 binding 18, the layout of the one vegetation buffer the
// culling compute pass reads and writes, and the culling, fade and transform maths the shader
// mirrors (shaders/vegetation_cull.comp.slang), so they are tested window-free.
//
// The vegetation buffer (one per scene, recreated when the plants change) holds, at the byte
// offsets VegetationParams names: the indirect arguments (kVegetationViewCount views x draws x
// rhi::kDrawIndexedIndirectCommandSize), the plant type table (VegetationTypeRecord), the draw
// table (VegetationDrawRecord, one per plant type and mesh primitive), the stored instances sorted
// by plant type (VegetationInstance) and the culled output (kVegetationViewCount views x
// slots_per_view InstanceData). Each frame the pass resets every view's arguments, then culls the
// instances once per view and appends, per visible plant and part, one InstanceData at the draw's
// slot range of the view and one to the draw's instance count; the lit and shadow passes bind the
// view's slot range as the instance stream and draw it indirectly (first instance 0, so
// drawIndirectFirstInstance is not needed).

#include <aurore/core/math.hpp>
#include <aurore/rhi/command_list.hpp>
#include <aurore/rhi/handles.hpp>
#include <aurore/scene_renderer/scene_logic.hpp>
#include <aurore/shadows/cascade_data.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace aurore::scene_renderer {

struct GrassInput; // grass_logic.hpp

// InstanceData::flags bit 2 (ADR-0037 section 3): a culled plant. Its InstanceData::reserved holds
// the foliage word (pack_foliage_word): the distance fade, which the lit fragment shader dithers
// out, and the plant type's flexibility, which scales its wind bending (0038:T003a).
inline constexpr std::uint32_t kInstanceFlagFoliage = 4U;

// The wind clock wraps at this period (seconds) so the shaders keep float precision; every wind
// frequency is a multiple of 1/16 Hz, so the wrap is seamless (ADR-0037 section 5, 0038:T003a).
inline constexpr double kWindPeriodSeconds = 4096.0;

// The views the pass culls for: the main view (0) and the sun cascades (1 to kCascadeCount).
inline constexpr std::uint32_t kVegetationViewCount = 1 + shadows::kCascadeCount;
// The fraction of a plant type's draw distance over which it fades out (ADR-0037 section 3).
inline constexpr float kVegetationFadeFraction = 0.1F;
// Threads per group of the culling pass.
inline constexpr std::uint32_t kVegetationGroupSize = 64;
// The culled output is capped (slots per view x views x 96 B): a larger vegetation is refused with
// a diagnostic and draws nothing.
inline constexpr std::size_t kMaxVegetationOutputBytes = std::size_t{512} << 20U;
// One culling dispatch covers every stored plant (and the argument reset every view's draws) in at
// most 65535 groups, Vulkan's minimum maxComputeWorkGroupCount.
inline constexpr std::uint32_t kMaxVegetationInstances = 65535U * kVegetationGroupSize;

// One stored plant (the 24 B record of world::PlantInstance and the `.veg` sidecar; this module
// does not depend on ecs).
struct VegetationInstance {
    std::uint32_t plant_type = 0;
    float position[3] = {0.0F, 0.0F, 0.0F};
    float yaw = 0.0F;
    float scale = 1.0F;
};
static_assert(sizeof(VegetationInstance) == 24);

// One drawable part of a plant type (a mesh primitive): its buffers and index range, its
// transform in the plant's space and its material, like a Draw.
struct VegetationDrawInput {
    rhi::BufferHandle position_buffer;
    rhi::BufferHandle attribute_buffer;
    rhi::BufferHandle index_buffer;
    std::uint32_t first_index = 0;
    std::uint32_t index_count = 0;
    core::Mat4 part_transform{1.0F};
    std::uint32_t material_index = 0;
    std::uint32_t bindless_texture_index = kNoTexture;
    bool alpha_masked = false;
    bool double_sided = false;
};

// One plant type: its draws are draws[first_draw, first_draw + draw_count); `radius` bounds every
// part around the plant's origin at scale 1 (the culling sphere); `stiffness` in [0, 1] (1: rigid,
// clamped) resists the wind's bending.
struct VegetationTypeInput {
    float draw_distance = 80.0F;
    bool cast_shadows = true;
    float radius = 1.0F;
    float stiffness = 0.5F;
    std::uint32_t first_draw = 0;
    std::uint32_t draw_count = 0;
};

// The scene's vegetation for one frame. The spans are not retained past begin_frame; the
// renderer rebuilds its buffer only when `revision` changes (the caller bumps it whenever the
// types, the draws or the instances change).
struct VegetationInput {
    std::span<const VegetationTypeInput> types;
    std::span<const VegetationDrawInput> draws;
    std::span<const VegetationInstance> instances;
    std::uint64_t revision = 0;
    std::uint32_t entity_index = kNoEntity;
    std::uint32_t entity_generation = 0;
    // Flags every culled plant carries besides kInstanceFlagFoliage (the editor's
    // kInstanceFlagUnlit in its Unlit view).
    std::uint32_t instance_flags = 0;
    // The scene's wind (ADR-0037 section 5): its velocity in m/s (the plants bend along its
    // horizontal part) and its gustiness in [0, 1]. Per frame: a change does not rebuild the
    // buffer. Non-finite values count as no wind.
    core::Vec3 wind_velocity{0.0F};
    float wind_gustiness = 0.0F;
    // The procedural ground grass (grass_logic.hpp, 0038:T003b), null when none; per frame, its
    // buffer follows GrassInput::terrain_revision. Not retained past begin_frame.
    const GrassInput* grass = nullptr;
};

// The plant type table record (32 B) of the vegetation buffer.
struct VegetationTypeRecord {
    float draw_distance;
    std::uint32_t cast_shadows;
    float radius;
    std::uint32_t first_draw;
    std::uint32_t draw_count;
    std::uint32_t first_instance; // in the sorted instance table
    std::uint32_t instance_count;
    float flexibility; // 1 - the clamped stiffness (0038:T003a)
};
static_assert(sizeof(VegetationTypeRecord) == 32);

// The draw table record (80 B): the part transform (column-major), the draw's type, its index
// range and the first slot of its range in each view's output.
struct VegetationDrawRecord {
    float part_transform[16];
    std::uint32_t plant_type;
    std::uint32_t index_count;
    std::uint32_t first_index;
    std::uint32_t slot_base;
};
static_assert(sizeof(VegetationDrawRecord) == 80);

// The record at set 0 binding 18 (rhi::kVegetationParamsSize, 656 B); shaders/
// vegetation_params.slang is the Slang twin. `view_projection[0]` is the main view's standard-depth
// view-projection (culled with its depth planes), [1..view_count-1] the cascades' (x/y planes
// only, so casters in front of the near plane count). `camera_position` w is the fade fraction.
// `flags` bit 0: there is vegetation to cull. `wind_time` is the wind clock (wind_time_seconds)
// and `wind` the wind's velocity (xyz, m/s) and gustiness (w), read by the foliage vertex stages
// (shaders/wind.slang, 0038:T003a); the grass block, the grass passes (0038:T003b), with
// `grass_shadow_margin` (grass_shadow_margin(), 0038:T005b) in the former padding word.
struct VegetationParams {
    float view_projection[kVegetationViewCount][16];
    float camera_position[4];
    std::uint32_t view_count;
    std::uint32_t instance_count;
    std::uint32_t draw_count;
    std::uint32_t type_count;
    std::uint32_t entity_index;
    std::uint32_t entity_generation;
    std::uint32_t slots_per_view;
    std::uint32_t flags;
    std::uint32_t types_offset;
    std::uint32_t draws_offset;
    std::uint32_t instances_offset;
    std::uint32_t args_offset;
    std::uint32_t output_offset;
    std::uint32_t instance_flags; // OR-ed with kInstanceFlagFoliage
    float wind_time;
    float grass_shadow_margin; // m: the grass view culling's margin for its shadows
    float wind[4];
    // The procedural grass (grass_logic.hpp, 0038:T003b; read when flags has kVegetationFlagGrass).
    float grass_density[4];     // blades per m² per terrain layer
    float grass_blade[4];       // height min, height max, width min, width max (m)
    float grass_terrain[4];     // the terrain's centre xyz, its sample spacing
    float grass_view[4];        // draw distance, cell size, colour variation, height scale
    std::int32_t grass_grid[4]; // origin cell x, z; cell counts x, z
    std::uint32_t grass_sample_count;
    std::uint32_t grass_heights_offset; // byte offsets in the grass buffer
    std::uint32_t grass_weights_offset;
    std::uint32_t grass_output_offset;
    std::uint32_t grass_args_offset;
    std::uint32_t grass_capacity; // blades the output holds
    std::uint32_t grass_pusher_count;
    float grass_max_density;
    float grass_pushers[8][4]; // x, z, radius, strength (kMaxGrassPushers)
};
static_assert(sizeof(VegetationParams) == 656);
static_assert(offsetof(VegetationParams, camera_position) == 320);
static_assert(offsetof(VegetationParams, view_count) == 336);
static_assert(offsetof(VegetationParams, entity_index) == 352);
static_assert(offsetof(VegetationParams, types_offset) == 368);
static_assert(offsetof(VegetationParams, output_offset) == 384);
static_assert(offsetof(VegetationParams, instance_flags) == 388);
static_assert(offsetof(VegetationParams, wind_time) == 392);
static_assert(offsetof(VegetationParams, wind) == 400);
static_assert(offsetof(VegetationParams, grass_density) == 416);
static_assert(offsetof(VegetationParams, grass_grid) == 480);
static_assert(offsetof(VegetationParams, grass_sample_count) == 496);
static_assert(offsetof(VegetationParams, grass_max_density) == 524);
static_assert(offsetof(VegetationParams, grass_pushers) == 528);
inline constexpr std::uint32_t kVegetationFlagActive = 1U;

// The vegetation buffer's layout and its initial bytes (the arguments zeroed, the tables and the
// sorted instances; the output is not included and needs no initial value).
struct VegetationBufferLayout {
    std::uint32_t args_offset = 0;
    std::uint32_t types_offset = 0;
    std::uint32_t draws_offset = 0;
    std::uint32_t instances_offset = 0;
    std::uint32_t output_offset = 0;
    std::uint32_t slots_per_view = 0;
    std::uint64_t total_size = 0;         // including the output
    std::vector<std::byte> initial_bytes; // [0, output_offset)
};

// The arguments of draw `draw` of view `view`: args_offset + (view * draw_count + draw) * 20.
[[nodiscard]] std::uint64_t vegetation_args_offset(const VegetationBufferLayout& layout,
                                                   std::uint32_t draw_count, std::uint32_t view,
                                                   std::uint32_t draw) noexcept;
// The first InstanceData byte of draw `slot_base` in view `view`'s output.
[[nodiscard]] std::uint64_t vegetation_output_offset(const VegetationBufferLayout& layout,
                                                     std::uint32_t view,
                                                     std::uint32_t slot_base) noexcept;

// Why a vegetation input cannot be drawn ("" when it can): a draw or type range out of bounds, a
// draw with an invalid buffer, an instance type out of range, a non-finite value, no index range,
// more plants than kMaxVegetationInstances (or view x draw arguments), or more output than
// kMaxVegetationOutputBytes. An input with no instances or no draws is drawable (it draws nothing).
[[nodiscard]] std::string vegetation_input_error(const VegetationInput& input);

// The layout and initial bytes of `input` (precondition: vegetation_input_error is empty). The
// instances are sorted by plant type (stable), each draw's slot range holds as many slots as its
// type has instances, and `slot_bases` receives one slot base per draw.
[[nodiscard]] VegetationBufferLayout
build_vegetation_buffer(const VegetationInput& input, std::vector<std::uint32_t>& slot_bases);

// The record for one frame: the main view's view-projection, the cascades' (empty = no shadow
// views), the camera position, the layout of the current buffer and the wind (the input's wind,
// sanitized, at the renderer's clock `time_seconds`).
[[nodiscard]] VegetationParams
make_vegetation_params(const VegetationInput& input, const VegetationBufferLayout& layout,
                       const core::Mat4& view_projection,
                       std::span<const shadows::ShadowCascadeData> cascades,
                       core::Vec3 camera_position, double time_seconds = 0.0);

// The wind clock of `time_seconds` (any origin): wrapped into [0, kWindPeriodSeconds); a
// non-finite time is 0.
[[nodiscard]] float wind_time_seconds(double time_seconds) noexcept;

// The foliage word of a culled plant (InstanceData::reserved, 0038:T003a): the fade in the low 16
// bits and the flexibility in the high 16, each clamped to [0, 1] and stored as unorm16.
[[nodiscard]] std::uint32_t pack_foliage_word(float fade, float flexibility) noexcept;
[[nodiscard]] float foliage_fade(std::uint32_t word) noexcept;
[[nodiscard]] float foliage_flexibility(std::uint32_t word) noexcept;

// The wind's state as the foliage vertex stages read it.
struct WindState {
    core::Vec3 velocity{0.0F}; // m/s; the plants bend along its horizontal part
    float gustiness = 0.0F;    // [0, 1]
    float time = 0.0F;         // the wind clock (wind_time_seconds)
};

// The bent world position of a plant vertex (the CPU mirror of shaders/wind.slang's wind_bend,
// ADR-0037 section 5 after Sousa 2007): `origin` is the plant part's origin (its model's
// translation) and `flexibility` in [0, 1] its type's. The main bending moves the vertex along the
// horizontal wind, more the higher it is above the origin, and keeps its distance to the origin
// (the plant does not stretch); the sway and the gusts vary it in time with a per-plant phase from
// the origin, and a small detail flutter moves the upper vertices. A rigid plant (flexibility 0),
// no horizontal wind, or a vertex at or below the origin's height do not move.
[[nodiscard]] core::Vec3 wind_bend(core::Vec3 world_position, core::Vec3 origin, float flexibility,
                                   const WindState& wind) noexcept;

// The per-plant phase in [0, 1) of `origin` (a hash of its horizontal position on a 1/64 m grid).
[[nodiscard]] float wind_phase(core::Vec3 origin) noexcept;

// The plant's world matrix: translate(position) * rotate_y(yaw) * scale(scale) * part.
[[nodiscard]] core::Mat4 vegetation_instance_model(const VegetationInstance& instance,
                                                   const core::Mat4& part_transform) noexcept;

// The distance fade: 1 nearer than (1 - kVegetationFadeFraction) x draw_distance, 0 at and past
// it, linear in between. A draw distance that is not positive gives 0.
[[nodiscard]] float vegetation_fade(float distance, float draw_distance) noexcept;

// True when a sphere is entirely outside the view's clip volume: its x/y planes always, its
// 0 <= z <= w planes when `depth_planes` (standard depth, as core::Camera::view_projection).
[[nodiscard]] bool sphere_outside_view(const core::Mat4& view_projection, core::Vec3 center,
                                       float radius, bool depth_planes) noexcept;

// The culling decision of one plant for one view (0 = the main view, which has depth planes):
// within its type's draw distance of the camera, a shadow caster when view > 0, and its sphere
// (radius x scale around its position) not outside the view.
[[nodiscard]] bool vegetation_visible(const VegetationParams& params,
                                      const VegetationTypeRecord& type,
                                      const VegetationInstance& instance,
                                      std::uint32_t view) noexcept;

} // namespace aurore::scene_renderer
