#include <aurore/core/math.hpp>
#include <aurore/scene_renderer/vegetation_logic.hpp>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <string>

namespace aurore::scene_renderer {

namespace {

// Table offsets are aligned so each table starts on a storage and vertex-friendly boundary.
constexpr std::uint64_t kTableAlignment = 256;

[[nodiscard]] std::uint64_t align_up(std::uint64_t value) noexcept {
    return (value + kTableAlignment - 1) / kTableAlignment * kTableAlignment;
}

template <class T>
void append(std::vector<std::byte>& bytes, std::uint64_t offset, const T& value) {
    std::memcpy(bytes.data() + offset, &value, sizeof(T));
}

// The wind constants, mirrored by shaders/wind.slang (keep the two in step). Every frequency is a
// multiple of 1/16 Hz so the clock's wrap at kWindPeriodSeconds is seamless.
constexpr float kTwoPi = 6.28318530718F;
constexpr float kWindSwayFrequency = 0.375F;   // Hz: the whole plant's sway
constexpr float kWindSwayAmount = 0.35F;       // the sway's share of the bending
constexpr float kWindGustFrequency = 0.125F;   // Hz: the gust waves
constexpr float kWindGustWavelength = 24.0F;   // m: the gust waves travel along the wind
constexpr float kWindDetailFrequency = 1.5F;   // Hz: the leaf flutter
constexpr float kWindBendScale = 0.25F;        // per m of height, at flexibility 1
constexpr float kWindBendResponse = 0.04F;     // bending per m/s of wind
constexpr float kWindDetailAmplitude = 0.004F; // m per m/s of wind, at flexibility 1
constexpr float kWindMaxSpeed = 20.0F;         // m/s: a stronger wind bends no further
constexpr float kWindDetailHeight = 1.0F;      // m above the origin where the flutter is full

[[nodiscard]] std::uint32_t unorm(float value, float steps) noexcept {
    return static_cast<std::uint32_t>(
        std::round(std::clamp(std::isfinite(value) ? value : 0.0F, 0.0F, 1.0F) * steps));
}

// The larger of the lengths of the matrix's axes.
[[nodiscard]] float largest_scale(const core::Mat4& matrix) noexcept {
    return std::max({glm::length(core::Vec3{matrix[0]}), glm::length(core::Vec3{matrix[1]}),
                     glm::length(core::Vec3{matrix[2]})});
}

[[nodiscard]] VegetationDrawRecord draw_record(const VegetationDrawInput& draw,
                                               std::uint32_t plant_type,
                                               std::uint32_t slot_base) noexcept {
    VegetationDrawRecord record{};
    std::memcpy(record.part_transform, glm::value_ptr(draw.part_transform),
                sizeof(record.part_transform));
    record.sphere[0] = draw.center.x;
    record.sphere[1] = draw.center.y;
    record.sphere[2] = draw.center.z;
    record.sphere[3] = draw.radius;
    record.plant_type = plant_type;
    record.version_count = draw.version_count + 1;
    record.slot_base = slot_base;
    record.versions[0] = {.index_count = draw.index_count,
                          .first_index = draw.first_index,
                          .error = 0.0F,
                          ._pad0 = 0};
    const float scale = largest_scale(draw.part_transform);
    float least = 1.0e-6F; // m: a version without any error still fades in
    for (std::uint32_t v = 0; v < draw.version_count; ++v) {
        const VegetationVersionInput& version = draw.versions.at(v);
        const float error = std::max(version.error * scale, least);
        record.versions[v + 1] = {.index_count = version.index_count,
                                  .first_index = version.first_index,
                                  .error = error,
                                  ._pad0 = 0};
        least = error * (1.0F + kVersionFadeFraction);
    }
    return record;
}

[[nodiscard]] float fraction(float value) noexcept {
    return value - std::floor(value);
}

// One round of the PCG hash (Jarzynski and Olano 2020), as shaders/wind.slang.
[[nodiscard]] std::uint32_t pcg_hash(std::uint32_t value) noexcept {
    const std::uint32_t state = (value * 747796405U) + 2891336453U;
    const std::uint32_t word = ((state >> ((state >> 28U) + 4U)) ^ state) * 277803737U;
    return (word >> 22U) ^ word;
}

[[nodiscard]] std::uint32_t grid_cell(float coordinate) noexcept {
    constexpr float kLimit = 1073741824.0F; // 2^30
    const float cell = std::clamp(std::floor(coordinate * 64.0F), -kLimit, kLimit);
    return static_cast<std::uint32_t>(static_cast<std::int32_t>(cell));
}

} // namespace

std::uint64_t vegetation_args_offset(const VegetationBufferLayout& layout, std::uint32_t draw_count,
                                     std::uint32_t view, std::uint32_t draw) noexcept {
    return layout.args_offset + (((std::uint64_t{view} * draw_count) + draw) *
                                 kVegetationVersionCount * rhi::kDrawIndexedIndirectCommandSize);
}

std::uint64_t vegetation_output_offset(const VegetationBufferLayout& layout, std::uint32_t view,
                                       std::uint32_t slot_base) noexcept {
    const std::uint64_t slot =
        view == 0 ? std::uint64_t{2} * slot_base
                  : ((std::uint64_t{view} + 1) * layout.slots_per_view) + slot_base;
    return layout.output_offset + (slot * sizeof(InstanceData));
}

std::string vegetation_input_error(const VegetationInput& input) {
    for (std::size_t t = 0; t < input.types.size(); ++t) {
        const VegetationTypeInput& type = input.types[t];
        if (std::uint64_t{type.first_draw} + type.draw_count > input.draws.size()) {
            return "plant type " + std::to_string(t) + " names draws past the draw list";
        }
        if (!std::isfinite(type.draw_distance) || !std::isfinite(type.radius) ||
            type.radius < 0.0F) {
            return "plant type " + std::to_string(t) + " has a non-finite distance or radius";
        }
    }
    for (std::size_t d = 0; d < input.draws.size(); ++d) {
        const VegetationDrawInput& draw = input.draws[d];
        if (draw.index_count == 0 || !core::is_finite(draw.part_transform)) {
            return "plant draw " + std::to_string(d) + " has no indices or a non-finite transform";
        }
        if (!draw.position_buffer.valid() || !draw.attribute_buffer.valid() ||
            !draw.index_buffer.valid()) {
            return "plant draw " + std::to_string(d) + " has an invalid buffer";
        }
        if (!core::is_finite(draw.center) || !std::isfinite(draw.radius)) {
            return "plant draw " + std::to_string(d) + " has a non-finite sphere";
        }
        if (draw.version_count > draw.versions.size()) {
            return "plant draw " + std::to_string(d) + " has too many versions";
        }
        for (std::uint32_t v = 0; v < draw.version_count; ++v) {
            if (draw.versions.at(v).index_count == 0 || !std::isfinite(draw.versions.at(v).error)) {
                return "plant draw " + std::to_string(d) +
                       " has a version without indices or with a non-finite error";
            }
        }
    }
    if (input.instances.size() > kMaxVegetationInstances ||
        input.draws.size() * kVegetationMaxViewCount > kMaxVegetationInstances) {
        return "the vegetation has more plants or draws than one culling dispatch covers";
    }
    std::vector<std::uint64_t> counts(input.types.size(), 0);
    for (std::size_t i = 0; i < input.instances.size(); ++i) {
        const VegetationInstance& instance = input.instances[i];
        if (instance.plant_type >= input.types.size()) {
            return "plant " + std::to_string(i) + " has a plant type out of range";
        }
        if (!std::isfinite(instance.position[0]) || !std::isfinite(instance.position[1]) ||
            !std::isfinite(instance.position[2]) || !std::isfinite(instance.yaw) ||
            !std::isfinite(instance.scale)) {
            return "plant " + std::to_string(i) + " has a non-finite value";
        }
        ++counts[instance.plant_type];
    }
    std::uint64_t slots = 0;
    for (std::size_t t = 0; t < input.types.size(); ++t) {
        slots += counts[t] * input.types[t].draw_count;
    }
    if (slots * kVegetationOutputSlots * sizeof(InstanceData) > kMaxVegetationOutputBytes) {
        return "the vegetation needs " + std::to_string(slots) +
               " instance slots per view, more than the output budget";
    }
    return {};
}

VegetationBufferLayout build_vegetation_buffer(const VegetationInput& input,
                                               std::vector<std::uint32_t>& slot_bases,
                                               std::uint32_t extra_views) {
    const auto type_count = static_cast<std::uint32_t>(input.types.size());
    const auto draw_count = static_cast<std::uint32_t>(input.draws.size());

    // Stable counting sort of the instances by plant type.
    std::vector<std::uint32_t> counts(type_count, 0);
    for (const VegetationInstance& instance : input.instances) {
        ++counts[instance.plant_type];
    }
    std::vector<std::uint32_t> first(type_count, 0);
    for (std::uint32_t t = 1; t < type_count; ++t) {
        first[t] = first[t - 1] + counts[t - 1];
    }

    VegetationBufferLayout layout;
    layout.args_offset = 0;
    layout.types_offset = static_cast<std::uint32_t>(
        align_up(std::uint64_t{kVegetationMaxViewCount} * draw_count * kVegetationVersionCount *
                 rhi::kDrawIndexedIndirectCommandSize));
    layout.draws_offset = static_cast<std::uint32_t>(
        align_up(layout.types_offset + (std::uint64_t{type_count} * sizeof(VegetationTypeRecord))));
    layout.instances_offset = static_cast<std::uint32_t>(
        align_up(layout.draws_offset + (std::uint64_t{draw_count} * sizeof(VegetationDrawRecord))));
    layout.output_offset = static_cast<std::uint32_t>(
        align_up(layout.instances_offset + (input.instances.size() * sizeof(VegetationInstance))));

    // Each draw's slot range holds one slot per instance of its type.
    slot_bases.assign(draw_count, 0);
    std::vector<std::uint32_t> draw_type(draw_count, 0);
    std::uint32_t slots = 0;
    for (std::uint32_t t = 0; t < type_count; ++t) {
        const VegetationTypeInput& type = input.types[t];
        for (std::uint32_t d = type.first_draw; d < type.first_draw + type.draw_count; ++d) {
            draw_type[d] = t;
            slot_bases[d] = slots;
            slots += counts[t];
        }
    }
    layout.slots_per_view = slots;
    layout.total_size =
        layout.output_offset +
        (std::uint64_t{kVegetationOutputSlots + extra_views} * slots * sizeof(InstanceData));

    std::vector<std::byte>& bytes = layout.initial_bytes;
    bytes.assign(layout.output_offset, std::byte{0});
    for (std::uint32_t t = 0; t < type_count; ++t) {
        const VegetationTypeInput& type = input.types[t];
        append(bytes, layout.types_offset + (std::uint64_t{t} * sizeof(VegetationTypeRecord)),
               VegetationTypeRecord{
                   .draw_distance = type.draw_distance,
                   .cast_shadows = type.cast_shadows ? 1U : 0U,
                   .radius = type.radius,
                   .first_draw = type.first_draw,
                   .draw_count = type.draw_count,
                   .first_instance = first[t],
                   .instance_count = counts[t],
                   .flexibility =
                       1.0F - std::clamp(std::isfinite(type.stiffness) ? type.stiffness : 1.0F,
                                         0.0F, 1.0F)});
    }
    for (std::uint32_t d = 0; d < draw_count; ++d) {
        append(bytes, layout.draws_offset + (std::uint64_t{d} * sizeof(VegetationDrawRecord)),
               draw_record(input.draws[d], draw_type[d], slot_bases[d]));
    }
    std::vector<std::uint32_t> next = first;
    for (const VegetationInstance& instance : input.instances) {
        append(bytes,
               layout.instances_offset +
                   (std::uint64_t{next[instance.plant_type]++} * sizeof(VegetationInstance)),
               instance);
    }
    return layout;
}

VegetationParams make_vegetation_params(const VegetationInput& input,
                                        const VegetationBufferLayout& layout,
                                        const core::Mat4& view_projection,
                                        std::span<const shadows::ShadowCascadeData> cascades,
                                        core::Vec3 camera_position, double time_seconds,
                                        const VegetationQuality& quality,
                                        std::uint32_t view_height) {
    VegetationParams params{};
    params.plant_distance_scale = quality.distance_scale;
    params.version_fade = kVersionFadeFraction;
    // The y row's length is the projection's scale: 1 / tan(half the vertical field of view).
    const float projection_scale = glm::length(
        core::Vec3{view_projection[0][1], view_projection[1][1], view_projection[2][1]});
    if (view_height > 0 && projection_scale > 0.0F) {
        params.version_limit = quality.version_error_pixels * 2.0F /
                               (projection_scale * static_cast<float>(view_height));
    }
    std::memcpy(params.view_projection[0].columns, glm::value_ptr(view_projection),
                sizeof(params.view_projection[0].columns));
    const std::size_t cascade_views =
        std::min<std::size_t>(cascades.size(), shadows::kCascadeCount);
    for (std::size_t c = 0; c < cascade_views; ++c) {
        std::memcpy(params.view_projection[c + 1].columns, cascades[c].view_projection,
                    sizeof(params.view_projection[0].columns));
        params.version_shadow_limits[c] =
            quality.shadow_version_error_texels * cascades[c].texel_world_size;
    }
    params.camera_position[0] = camera_position.x;
    params.camera_position[1] = camera_position.y;
    params.camera_position[2] = camera_position.z;
    params.camera_position[3] = kVegetationFadeFraction;
    params.view_count = static_cast<std::uint32_t>(1 + cascade_views);
    params.instance_count = static_cast<std::uint32_t>(input.instances.size());
    params.draw_count = static_cast<std::uint32_t>(input.draws.size());
    params.type_count = static_cast<std::uint32_t>(input.types.size());
    params.entity_index = input.entity_index;
    params.entity_generation = input.entity_generation;
    params.slots_per_view = layout.slots_per_view;
    params.flags = params.instance_count > 0 && params.draw_count > 0 ? kVegetationFlagActive : 0U;
    params.types_offset = layout.types_offset;
    params.draws_offset = layout.draws_offset;
    params.instances_offset = layout.instances_offset;
    params.args_offset = layout.args_offset;
    params.output_offset = layout.output_offset;
    params.instance_flags = input.instance_flags;
    params.wind_time = wind_time_seconds(time_seconds);
    const bool wind_finite = std::isfinite(input.wind_velocity.x) &&
                             std::isfinite(input.wind_velocity.y) &&
                             std::isfinite(input.wind_velocity.z);
    if (wind_finite) {
        params.wind[0] = input.wind_velocity.x;
        params.wind[1] = input.wind_velocity.y;
        params.wind[2] = input.wind_velocity.z;
    }
    params.wind[3] =
        std::isfinite(input.wind_gustiness) ? std::clamp(input.wind_gustiness, 0.0F, 1.0F) : 0.0F;
    return params;
}

void add_view_from_above(VegetationParams& params, const core::Mat4& view_projection,
                         float texel_size, const VegetationQuality& quality) noexcept {
    params.above_view = params.view_count++;
    std::memcpy(params.view_projection[params.above_view].columns, glm::value_ptr(view_projection),
                sizeof(params.view_projection[0].columns));
    params.version_above_limit = quality.shadow_version_error_texels * texel_size;
}

std::uint32_t add_spot_view(VegetationParams& params, const core::Mat4& view_projection,
                            std::uint32_t map_size, const VegetationQuality& quality) noexcept {
    const std::uint32_t view = params.view_count++;
    if (params.first_spot_view == 0) {
        params.first_spot_view = view;
    }
    std::memcpy(params.view_projection[view].columns, glm::value_ptr(view_projection),
                sizeof(params.view_projection[0].columns));
    // The x row's length is the projection's scale: the map is 2 / scale metres wide at 1 m.
    const float scale = glm::length(
        core::Vec3{view_projection[0][0], view_projection[1][0], view_projection[2][0]});
    params.version_spot_limits[view - params.first_spot_view] =
        quality.shadow_version_error_texels * 2.0F / (scale * static_cast<float>(map_size));
    return view;
}

float wind_time_seconds(double time_seconds) noexcept {
    if (!std::isfinite(time_seconds)) {
        return 0.0F;
    }
    const double wrapped =
        time_seconds - (std::floor(time_seconds / kWindPeriodSeconds) * kWindPeriodSeconds);
    return static_cast<float>(std::clamp(wrapped, 0.0, std::nextafter(kWindPeriodSeconds, 0.0)));
}

std::uint32_t pack_foliage_word(float fade, float flexibility, float weight,
                                bool outgoing) noexcept {
    return unorm(fade, 255.0F) | (unorm(weight, 127.0F) << 8U) | (outgoing ? 0x8000U : 0U) |
           (unorm(flexibility, 65535.0F) << 16U);
}

float foliage_fade(std::uint32_t word) noexcept {
    return static_cast<float>(word & 0xFFU) / 255.0F;
}

float foliage_weight(std::uint32_t word) noexcept {
    return static_cast<float>((word >> 8U) & 0x7FU) / 127.0F;
}

bool foliage_outgoing(std::uint32_t word) noexcept {
    return (word & 0x8000U) != 0;
}

float foliage_flexibility(std::uint32_t word) noexcept {
    return static_cast<float>(word >> 16U) / 65535.0F;
}

float wind_phase(core::Vec3 origin) noexcept {
    const std::uint32_t hash =
        pcg_hash((grid_cell(origin.x) * 0x8DA6B343U) ^ (grid_cell(origin.z) * 0xD8163841U));
    return static_cast<float>(hash >> 8U) * (1.0F / 16777216.0F);
}

float wind_gust(core::Vec3 place, const WindState& wind) noexcept {
    const glm::vec2 horizontal{wind.velocity.x, wind.velocity.z};
    const float speed = glm::length(horizontal);
    if (!(speed > 1.0e-4F)) {
        return 1.0F;
    }
    const float along = glm::dot(glm::vec2{place.x, place.z}, horizontal / speed);
    const float wave = 0.5F + (0.5F * std::sin(kTwoPi * fraction((kWindGustFrequency * wind.time) -
                                                                 (along / kWindGustWavelength))));
    return 1.0F + (std::clamp(wind.gustiness, 0.0F, 1.0F) * wave);
}

core::Vec3 wind_bend(core::Vec3 world_position, core::Vec3 origin, float flexibility,
                     const WindState& wind) noexcept {
    const glm::vec2 horizontal{wind.velocity.x, wind.velocity.z};
    const float speed = glm::length(horizontal);
    const float flex = std::clamp(flexibility, 0.0F, 1.0F);
    const core::Vec3 relative = world_position - origin;
    const float height = std::max(relative.y, 0.0F);
    if (!(speed > 1.0e-4F) || !(flex > 0.0F) || !(height > 0.0F)) {
        return world_position;
    }
    const glm::vec2 direction = horizontal / speed;
    const float clamped_speed = std::min(speed, kWindMaxSpeed);
    const float phase = wind_phase(origin);
    const float t = wind.time;

    // The strength: a steady lean, swaying with the plant's phase and raised by the gust waves
    // that travel along the wind.
    const float sway = std::sin(kTwoPi * fraction((kWindSwayFrequency * t) + phase));
    const float gust = wind_gust(origin, wind);
    const float strength =
        clamped_speed * kWindBendResponse * gust * (1.0F + (kWindSwayAmount * sway));

    // Main bending (Sousa 2007): a height factor growing faster than linearly, then the length
    // from the origin restored.
    const float x = height * flex * kWindBendScale;
    const float base = x + 1.0F;
    const float bend = (base * base * base * base) - (base * base);
    core::Vec3 bent = relative;
    bent.x += direction.x * strength * bend;
    bent.z += direction.y * strength * bend;
    const float length = glm::length(relative);
    const float bent_length = glm::length(bent);
    if (bent_length > 0.0F) {
        bent *= length / bent_length;
    }

    // Detail flutter of the upper vertices: up and across the wind, phased per vertex.
    const float detail_phase = fraction((kWindDetailFrequency * t) + phase +
                                        glm::dot(relative, core::Vec3{1.7F, 2.3F, 1.1F}));
    const float amplitude = kWindDetailAmplitude * clamped_speed * flex *
                            std::clamp(height / kWindDetailHeight, 0.0F, 1.0F);
    const core::Vec3 side{-direction.y, 0.0F, direction.x};
    bent += amplitude * ((core::Vec3{0.0F, 1.0F, 0.0F} * std::sin(kTwoPi * detail_phase)) +
                         (side * (0.5F * std::cos(kTwoPi * detail_phase))));
    return origin + bent;
}

core::Mat4 vegetation_instance_model(const VegetationInstance& instance,
                                     const core::Mat4& part_transform) noexcept {
    const float c = std::cos(instance.yaw);
    const float s = std::sin(instance.yaw);
    const float k = instance.scale;
    // translate * rotate_y * uniform scale, column-major.
    const core::Mat4 plant{
        glm::vec4{c * k, 0.0F, -s * k, 0.0F}, glm::vec4{0.0F, k, 0.0F, 0.0F},
        glm::vec4{s * k, 0.0F, c * k, 0.0F},
        glm::vec4{instance.position[0], instance.position[1], instance.position[2], 1.0F}};
    return plant * part_transform;
}

float vegetation_fade(float distance, float draw_distance) noexcept {
    if (!(draw_distance > 0.0F)) {
        return 0.0F;
    }
    const float band = kVegetationFadeFraction * draw_distance;
    return std::clamp((draw_distance - distance) / band, 0.0F, 1.0F);
}

bool sphere_outside_view(const core::Mat4& view_projection, core::Vec3 center, float radius,
                         bool depth_planes) noexcept {
    const auto row = [&view_projection](int r) {
        return glm::vec4{view_projection[0][r], view_projection[1][r], view_projection[2][r],
                         view_projection[3][r]};
    };
    const glm::vec4 x = row(0);
    const glm::vec4 y = row(1);
    const glm::vec4 z = row(2);
    const glm::vec4 w = row(3);
    const std::array<glm::vec4, 6> planes{w + x, w - x, w + y, w - y, z, w - z};
    const std::size_t plane_count = depth_planes ? 6 : 4;
    for (std::size_t p = 0; p < plane_count; ++p) {
        const glm::vec4& plane = planes.at(p);
        const core::Vec3 normal{plane.x, plane.y, plane.z};
        if (glm::dot(normal, center) + plane.w < -radius * glm::length(normal)) {
            return true;
        }
    }
    return false;
}

namespace {

[[nodiscard]] bool is_spot_view(const VegetationParams& params, std::uint32_t view) noexcept {
    return params.first_spot_view != 0 && view >= params.first_spot_view;
}

} // namespace

bool vegetation_visible(const VegetationParams& params, const VegetationTypeRecord& type,
                        const VegetationInstance& instance, std::uint32_t view) noexcept {
    const bool above = view > 0 && view == params.above_view;
    if (view >= params.view_count || (view > 0 && !above && type.cast_shadows == 0)) {
        return false;
    }
    const core::Vec3 position{instance.position[0], instance.position[1], instance.position[2]};
    const core::Vec3 camera{params.camera_position[0], params.camera_position[1],
                            params.camera_position[2]};
    const bool spot = is_spot_view(params, view);
    if (!above && !spot &&
        !(glm::length(position - camera) < type.draw_distance * params.plant_distance_scale)) {
        return false;
    }
    const core::Mat4 view_projection = glm::make_mat4(&params.view_projection[view].columns[0][0]);
    return !sphere_outside_view(view_projection, position, type.radius * instance.scale,
                                view == 0 || spot);
}

float plant_version_limit(const VegetationParams& params, const VegetationDrawRecord& draw,
                          const VegetationInstance& instance, std::uint32_t view) noexcept {
    if (view > 0 && view == params.above_view) {
        return params.version_above_limit / instance.scale;
    }
    const bool spot = is_spot_view(params, view);
    if (view > 0 && !spot) {
        return params.version_shadow_limits[view - 1] / instance.scale;
    }
    const core::Mat4 plant = vegetation_instance_model(instance, core::Mat4{1.0F});
    const core::Vec3 center{plant *
                            glm::vec4{draw.sphere[0], draw.sphere[1], draw.sphere[2], 1.0F}};
    const core::Vec3 camera{params.camera_position[0], params.camera_position[1],
                            params.camera_position[2]};
    const auto& matrix = params.view_projection[view].columns;
    const float away =
        spot ? glm::dot(core::Vec3{matrix[0][3], matrix[1][3], matrix[2][3]}, center) + matrix[3][3]
             : glm::length(center - camera);
    const float nearest = std::max(away - (draw.sphere[3] * instance.scale), 0.0F);
    return (spot ? params.version_spot_limits[view - params.first_spot_view]
                 : params.version_limit) *
           nearest / instance.scale;
}

PlantVersionChoice choose_plant_version(const VegetationDrawRecord& draw, float limit,
                                        float fade) noexcept {
    PlantVersionChoice choice;
    float error = 0.0F;
    const std::uint32_t count = std::min(draw.version_count, kVegetationVersionCount);
    for (std::uint32_t v = 1; v < count; ++v) {
        if (draw.versions[v].error <= limit) {
            choice.version = v;
            choice.outgoing = v;
            error = draw.versions[v].error;
        }
    }
    if (choice.version > 0 && fade > 0.0F) {
        choice.weight = std::clamp(((limit / error) - 1.0F) / fade, 0.0F, 1.0F);
        if (choice.weight < 1.0F) {
            choice.outgoing = choice.version - 1;
        }
    }
    return choice;
}

} // namespace aurore::scene_renderer
