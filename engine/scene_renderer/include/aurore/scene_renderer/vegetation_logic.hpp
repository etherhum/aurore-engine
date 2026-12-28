#pragma once

// GPU-driven vegetation, CPU side (ADR-0037 sections 3 and 8, 0038:T003): the renderer's input,
// the VegetationParams record, the layout of the one vegetation buffer the
// culling compute pass reads and writes, and the culling, fade and transform maths the shader
// mirrors (shaders/vegetation_cull.comp.slang), so they are tested window-free.
//
// The vegetation buffer (one per scene, recreated when the plants change) holds, at the byte
// offsets VegetationParams names: the indirect arguments (kVegetationMaxViewCount views x draws x
// kVegetationVersionCount versions x rhi::kDrawIndexedIndirectCommandSize), the plant type table
// (VegetationTypeRecord), the draw table (VegetationDrawRecord, one per plant type and mesh
// primitive), the stored instances sorted by plant type (VegetationInstance) and the culled output
// (InstanceData, vegetation_output_offset). Each frame the pass chooses, per visible plant, view
// and part, the coarsest version whose error the view cannot show (ADR-0053), counts them, and
// writes one InstanceData each. The versions of a draw share its slot range of the view, one after
// the other: the lit and shadow passes bind that range as the instance stream and draw the versions
// indirectly, each with its first instance (Vulkan's drawIndirectFirstInstance). In the main view a
// part near the limit of a version is drawn in two of them, so its range is twice as long.

#include <aurore/core/math.hpp>
#include <aurore/gpu_layouts/vegetation.hpp>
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
// the foliage word (pack_foliage_word): the distance fade and the cross-fade of two versions, which
// the lit fragment shader dithers, and the plant type's flexibility, which scales its wind bending
// (0038:T003a).
using gpu_layouts::kInstanceFlagFoliage;

// The wind clock wraps at this period (seconds) so the shaders keep float precision; every wind
// frequency is a multiple of 1/16 Hz, so the wrap is seamless (ADR-0037 section 5, 0038:T003a).
inline constexpr double kWindPeriodSeconds = 4096.0;

// The views the pass culls for: the main view (0) and the sun cascades (1 to kCascadeCount).
using gpu_layouts::kVegetationViewCount;
static_assert(kVegetationViewCount == 1 + shadows::kCascadeCount);
// The same with the map from above, in a frame that draws it: the last view.
using gpu_layouts::kVegetationExtraViewCount;
using gpu_layouts::kVegetationMaxViewCount;
// The fraction of a plant type's draw distance over which it fades out (ADR-0037 section 3).
inline constexpr float kVegetationFadeFraction = 0.1F;
// The versions of a plant part: the original, then up to three simplified ones (ADR-0053).
using gpu_layouts::kVegetationVersionCount;
// A version fades in, against the finer one, from the distance where its error meets the limit
// until this share further.
inline constexpr float kVersionFadeFraction = 0.2F;
// Threads per group of the culling pass.
inline constexpr std::uint32_t kVegetationGroupSize = 64;
// The slots of the culled output per draw and plant: two in the main view, one per cascade.
inline constexpr std::uint32_t kVegetationOutputSlots = 2 + shadows::kCascadeCount;
// The culled output is capped (kVegetationOutputSlots x 96 B): a larger vegetation is refused with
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
static_assert(sizeof(VegetationInstance) == gpu_layouts::kVegetationInstanceSize);

// A simplified version of a part: a range of the same index buffer, and how far in metres its
// surface may be from the original's, in the mesh's space (assets::MeshVersion).
struct VegetationVersionInput {
    std::uint32_t first_index = 0;
    std::uint32_t index_count = 0;
    float error = 0.0F;
    friend bool operator==(const VegetationVersionInput&, const VegetationVersionInput&) = default;
};

// One drawable part of a plant type (a mesh primitive): its buffers and index range, its
// transform in the plant's space and its material, like a Draw; then a sphere around it in the
// plant's space, which gives its distance, and its simplified versions, finest first.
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
    core::Vec3 center{0.0F};
    float radius = 0.0F;
    core::Vec3 half_size{0.0F}; // of the box around it, with the same centre
    std::array<VegetationVersionInput, kVegetationVersionCount - 1> versions{};
    std::uint32_t version_count = 0; // of `versions`
};

// One plant type: its draws are draws[first_draw, first_draw + draw_count); `radius` bounds every
// part around the plant's origin at scale 1 (the culling sphere); `stiffness` in [0, 1] (1: rigid,
// clamped) resists the wind's bending. Leaves fall from a `tree` (leaf_logic.hpp).
struct VegetationTypeInput {
    float draw_distance = 80.0F;
    bool cast_shadows = true;
    float radius = 1.0F;
    float stiffness = 0.5F;
    std::uint32_t first_draw = 0;
    std::uint32_t draw_count = 0;
    bool tree = false;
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
static_assert(sizeof(VegetationTypeRecord) == gpu_layouts::kVegetationTypeSize);

// One version in the draw table; `error` is in the plant's space at scale 1.
struct VegetationVersionRecord {
    std::uint32_t index_count;
    std::uint32_t first_index;
    float error;
    std::uint32_t _pad0;
};

// The draw table record (160 B): the part transform (column-major), its sphere, the draw's type,
// the first slot of its range (vegetation_output_offset) and its versions, the original first. The
// errors grow by at least kVersionFadeFraction, so that two cross-fades never overlap. A version
// past `version_count` has no indices.
struct VegetationDrawRecord {
    float part_transform[16];
    float sphere[4]; // centre, radius
    std::uint32_t plant_type;
    std::uint32_t version_count;
    std::uint32_t slot_base;
    std::uint32_t _pad0;
    VegetationVersionRecord versions[kVegetationVersionCount];
};
static_assert(sizeof(VegetationDrawRecord) == gpu_layouts::kVegetationDrawSize);

// The vegetation record, defined in shaders/layouts/vegetation.slang: the views to cull
// for, the buffers' byte offsets, the wind (`wind_time` is wind_time_seconds) and the grass block
// (grass_logic.hpp).
using gpu_layouts::kVegetationFlagActive;
using gpu_layouts::VegetationParams;
static_assert(rhi::kDrawIndexedIndirectCommandSize == gpu_layouts::kDrawIndexedIndirectSize);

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

// The arguments of the versions of draw `draw` of view `view`, one after the other:
// args_offset + (view * draw_count + draw) * kVegetationVersionCount * 20.
[[nodiscard]] std::uint64_t vegetation_args_offset(const VegetationBufferLayout& layout,
                                                   std::uint32_t draw_count, std::uint32_t view,
                                                   std::uint32_t draw) noexcept;
// The first InstanceData byte of draw `slot_base` in view `view`'s output: the main view has two
// slots for each one of a cascade.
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
// type has instances, and `slot_bases` receives one slot base per draw. `extra_views` leaves room
// for the instances of as many views after the cascades: the map from above and the spots'.
[[nodiscard]] VegetationBufferLayout build_vegetation_buffer(const VegetationInput& input,
                                                             std::vector<std::uint32_t>& slot_bases,
                                                             std::uint32_t extra_views = 0);

// The record for one frame: the main view's view-projection, the cascades' (empty = no shadow
// views), the camera position, the layout of the current buffer and the wind (the input's wind,
// sanitized, at the renderer's clock `time_seconds`), the draw distances' scale and the versions'
// limits for a view of `view_height` pixels (0: the main view draws the originals).
[[nodiscard]] VegetationParams
make_vegetation_params(const VegetationInput& input, const VegetationBufferLayout& layout,
                       const core::Mat4& view_projection,
                       std::span<const shadows::ShadowCascadeData> cascades,
                       core::Vec3 camera_position, double time_seconds = 0.0,
                       const VegetationQuality& quality = {}, std::uint32_t view_height = 0);

// Adds the map from above to a record: its view-projection and the size of its texels (m). It takes
// every plant inside its planes, whatever the draw distance and the shadows, and at rest, so what
// it holds does not depend on the camera or the time.
void add_view_from_above(VegetationParams& params, const core::Mat4& view_projection,
                         float texel_size, const VegetationQuality& quality = {}) noexcept;

// Adds the map of a spot, `map_size` texels a side, after the map from above if there is one, and
// returns its view. It takes every caster inside its planes, likewise at rest.
std::uint32_t add_spot_view(VegetationParams& params, const core::Mat4& view_projection,
                            std::uint32_t map_size, const VegetationQuality& quality = {}) noexcept;

// The wind clock of `time_seconds` (any origin): wrapped into [0, kWindPeriodSeconds); a
// non-finite time is 0.
[[nodiscard]] float wind_time_seconds(double time_seconds) noexcept;

// The foliage word of a culled plant (InstanceData::reserved, 0038:T003a), each value clamped to
// [0, 1]: the distance fade in the low 8 bits, then the weight of the version that fades in (7
// bits) and whether this instance is the outgoing one, which shows the pixels the other leaves, and
// the flexibility in the high 16 bits.
[[nodiscard]] std::uint32_t pack_foliage_word(float fade, float flexibility, float weight = 1.0F,
                                              bool outgoing = false) noexcept;
[[nodiscard]] float foliage_fade(std::uint32_t word) noexcept;
[[nodiscard]] float foliage_flexibility(std::uint32_t word) noexcept;
[[nodiscard]] float foliage_weight(std::uint32_t word) noexcept;
[[nodiscard]] bool foliage_outgoing(std::uint32_t word) noexcept;

// The wind's state as the foliage vertex stages read it.
struct WindState {
    core::Vec3 velocity{0.0F}; // m/s; the plants bend along its horizontal part
    float gustiness = 0.0F;    // [0, 1]
    float time = 0.0F;         // the wind clock (wind_time_seconds)
};

// The factor in [1, 2] by which the gust wave at `place` raises the wind.
[[nodiscard]] float wind_gust(core::Vec3 place, const WindState& wind) noexcept;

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

// The culling decision of one plant for one view (0 = the main view, which has depth planes, as the
// spots' maps have; the map from above only looks at the sphere, and a spot's does not look at the
// distance):
// within its type's draw distance of the camera, a shadow caster when view > 0, and its sphere
// (radius x scale around its position) not outside the view.
[[nodiscard]] bool vegetation_visible(const VegetationParams& params,
                                      const VegetationTypeRecord& type,
                                      const VegetationInstance& instance,
                                      std::uint32_t view) noexcept;

// The error, in the plant's space at scale 1, that a version of `draw` may have in `view`: in the
// main view a number of pixels at the nearest point of the part's sphere, in a spot's map likewise
// a number of texels, in a cascade a number of its texels.
[[nodiscard]] float plant_version_limit(const VegetationParams& params,
                                        const VegetationDrawRecord& draw,
                                        const VegetationInstance& instance,
                                        std::uint32_t view) noexcept;

// The version of a part to draw. While `weight` < 1, `outgoing` is the finer one it replaces, drawn
// too with the opposite dither pattern; otherwise `outgoing` is `version`.
struct PlantVersionChoice {
    std::uint32_t version = 0;
    std::uint32_t outgoing = 0;
    float weight = 1.0F;
};
// The coarsest version whose error is at most `limit`, fading in until (1 + fade) x its error.
// Without a fade (0, the cascades') it changes directly.
[[nodiscard]] PlantVersionChoice choose_plant_version(const VegetationDrawRecord& draw, float limit,
                                                      float fade) noexcept;

} // namespace aurore::scene_renderer
