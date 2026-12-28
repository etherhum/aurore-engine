// vegetation_cull.comp.slang - ADR-0037 section 3 (0038:T003) and ADR-0053 (0050:T003): the GPU
// culling of the stored plants and the choice of a version of each of their parts. The vegetation
// buffer (pass.vegetation, one storage range) holds the indirect arguments, the plant type and draw
// tables, the stored instances sorted by type and the culled output, at the byte offsets of the
// VegetationParams record (pass.params); its C++ twin is scene_renderer/vegetation_logic.{hpp,cpp},
// whose maths this shader mirrors.
//
// The versions of a draw share one range of slots per view, so four passes fill it:
// Reset (one thread per view and draw) writes the arguments of every version with no instance.
// Count (one thread per plant) adds each visible part to the instance count of its version.
// Ranges (one thread per view and draw) turns the counts into first instances and resets them.
// Write (one thread per plant) appends one InstanceData per visible part and version: the slot
// comes from an atomic add on the instance count, the model is translate * rotate_y(yaw) * scale *
// part, the colour white, the entity the vegetation's, the flags kInstanceFlagFoliage plus the
// record's instance flags and the reserved word the foliage word (scene_renderer::
// pack_foliage_word).
//
// A plant is visible in a view within its type's draw distance from the camera, as a shadow caster
// only in a cascade, with its bounding sphere inside the view's x/y planes and, for the main view,
// its depth planes. The map from above takes every plant inside its x/y planes, and the map of a
// spot every caster inside its planes, whatever the distance from the camera and at rest.

import layouts.vegetation;

struct PassResources {
    StructuredBuffer<VegetationParams> params; // one record
    RWByteAddressBuffer vegetation;
};

ParameterBlock<PassResources> pass;

[[vk::push_constant]]
VegetationCullPushConstants pc;

float4 view_row(VegetationView view, uint row) {
    return float4(view.columns[0][row], view.columns[1][row], view.columns[2][row],
                  view.columns[3][row]);
}

// scene_renderer::sphere_outside_view.
bool sphere_outside(VegetationView view, float3 center, float radius, bool depth_planes) {
    const float4 x = view_row(view, 0);
    const float4 y = view_row(view, 1);
    const float4 z = view_row(view, 2);
    const float4 w = view_row(view, 3);
    float4 planes[6] = { w + x, w - x, w + y, w - y, z, w - z };
    const uint plane_count = depth_planes ? 6 : 4;
    for (uint p = 0; p < plane_count; ++p) {
        if (dot(planes[p].xyz, center) + planes[p].w < -radius * length(planes[p].xyz)) {
            return true;
        }
    }
    return false;
}

// scene_renderer::vegetation_fade.
float fade_of(float distance, float draw_distance, float fraction) {
    if (!(draw_distance > 0.0)) {
        return 0.0;
    }
    return saturate((draw_distance - distance) / (fraction * draw_distance));
}

uint pack_unorm(float value, float steps) {
    return uint(round(saturate(value) * steps));
}

// scene_renderer::pack_foliage_word.
uint foliage_word(float fade, float flexibility, float weight, bool outgoing) {
    return pack_unorm(fade, 255.0) | (pack_unorm(weight, 127.0) << 8) | (outgoing ? 0x8000u : 0u) |
           (pack_unorm(flexibility, 65535.0) << 16);
}

void store_column(uint address, float4 column) {
    pass.vegetation.Store4(address, asuint(column));
}

uint args_address(VegetationParams params, uint view, uint draw, uint version) {
    return params.args_offset +
           ((view * params.draw_count + draw) * kVegetationVersionCount + version) *
               kDrawIndexedIndirectSize;
}

// The byte offsets of scene_renderer::VegetationDrawRecord's fields.
static const uint kDrawSphere = 64;
static const uint kDrawVersionCount = 84;
static const uint kDrawSlotBase = 88;
static const uint kDrawVersions = 96;
static const uint kVersionSize = 16; // index count, first index, error

// scene_renderer::PlantVersionChoice.
struct VersionChoice {
    uint version;
    uint outgoing; // `version` itself without a cross-fade
    float weight;
};

// scene_renderer::choose_plant_version.
VersionChoice choose_version(uint record, float limit, float fade) {
    const uint count = pass.vegetation.Load(record + kDrawVersionCount);
    VersionChoice choice = { 0, 0, 1.0 };
    float error = 0.0;
    for (uint v = 1; v < count; ++v) {
        const float next = asfloat(pass.vegetation.Load(record + kDrawVersions + v * kVersionSize + 8));
        if (next <= limit) {
            choice.version = v;
            choice.outgoing = v;
            error = next;
        }
    }
    if (choice.version > 0 && fade > 0.0) {
        choice.weight = saturate((limit / error - 1.0) / fade);
        if (choice.weight < 1.0) {
            choice.outgoing = choice.version - 1;
        }
    }
    return choice;
}

void reset_arguments(VegetationParams params, uint view, uint draw) {
    const uint record = params.draws_offset + draw * kVegetationDrawSize;
    for (uint v = 0; v < kVegetationVersionCount; ++v) {
        // index count, instance count, first index, vertex offset, first instance.
        const uint2 range = pass.vegetation.Load2(record + kDrawVersions + v * kVersionSize);
        const uint address = args_address(params, view, draw, v);
        pass.vegetation.Store4(address, uint4(range.x, 0, range.y, 0));
        pass.vegetation.Store(address + 16, 0);
    }
}

void make_ranges(VegetationParams params, uint view, uint draw) {
    uint first = 0;
    for (uint v = 0; v < kVegetationVersionCount; ++v) {
        const uint address = args_address(params, view, draw, v);
        const uint count = pass.vegetation.Load(address + 4);
        pass.vegetation.Store(address + 4, 0);
        pass.vegetation.Store(address + 16, first);
        first += count;
    }
}

[shader("compute")][numthreads(64, 1, 1)] void main(uint3 id : SV_DispatchThreadID) {
    const VegetationParams params = pass.params[0];
    if ((params.flags & kVegetationFlagActive) == 0) {
        return;
    }
    if (pc.mode == kVegetationModeReset || pc.mode == kVegetationModeRanges) {
        if (id.x >= params.view_count * params.draw_count) {
            return;
        }
        const uint view = id.x / params.draw_count;
        const uint draw = id.x % params.draw_count;
        if (pc.mode == kVegetationModeReset) {
            reset_arguments(params, view, draw);
        } else {
            make_ranges(params, view, draw);
        }
        return;
    }

    if (id.x >= params.instance_count) {
        return;
    }
    const uint plant_address = params.instances_offset + id.x * kVegetationInstanceSize;
    const uint plant_type = pass.vegetation.Load(plant_address);
    const float3 position = asfloat(pass.vegetation.Load3(plant_address + 4));
    const float yaw = asfloat(pass.vegetation.Load(plant_address + 16));
    const float scale = asfloat(pass.vegetation.Load(plant_address + 20));

    const uint type_address = params.types_offset + plant_type * kVegetationTypeSize;
    const float draw_distance =
        asfloat(pass.vegetation.Load(type_address)) * params.plant_distance_scale;
    const uint cast_shadows = pass.vegetation.Load(type_address + 4);
    const float radius = asfloat(pass.vegetation.Load(type_address + 8));
    const uint first_draw = pass.vegetation.Load(type_address + 12);
    const uint draw_count = pass.vegetation.Load(type_address + 16);
    const float flexibility = asfloat(pass.vegetation.Load(type_address + 28));

    const float distance = length(position - params.camera_position.xyz);
    const bool near = distance < draw_distance;
    if (!near && params.above_view == 0 && params.first_spot_view == 0) {
        return;
    }
    const float fade = fade_of(distance, draw_distance, params.camera_position.w);

    // scene_renderer::vegetation_instance_model's plant matrix (columns).
    const float c = cos(yaw);
    const float s = sin(yaw);
    const float4 plant0 = float4(c * scale, 0.0, -s * scale, 0.0);
    const float4 plant1 = float4(0.0, scale, 0.0, 0.0);
    const float4 plant2 = float4(s * scale, 0.0, c * scale, 0.0);
    const float4 plant3 = float4(position, 1.0);

    for (uint view = 0; view < params.view_count; ++view) {
        // The map from above and the spots' (scene_renderer::add_view_from_above, add_spot_view).
        const bool above = view != 0 && view == params.above_view;
        const bool spot = params.first_spot_view != 0 && view >= params.first_spot_view;
        const bool at_rest = above || spot;
        if ((!at_rest && !near) || (view != 0 && !above && cast_shadows == 0)) {
            continue;
        }
        if (sphere_outside(params.view_projection[view], position, radius * scale,
                           view == 0 || spot)) {
            continue;
        }
        for (uint d = first_draw; d < first_draw + draw_count; ++d) {
            const uint record = params.draws_offset + d * kVegetationDrawSize;
            // scene_renderer::plant_version_limit.
            float limit;
            if (view == 0 || spot) {
                const float4 sphere = asfloat(pass.vegetation.Load4(record + kDrawSphere));
                const float3 center =
                    (plant0 * sphere.x + plant1 * sphere.y + plant2 * sphere.z + plant3).xyz;
                const float away =
                    spot ? dot(view_row(params.view_projection[view], 3), float4(center, 1.0))
                         : length(center - params.camera_position.xyz);
                const float nearest = max(away - sphere.w * scale, 0.0);
                limit = (spot ? params.version_spot_limits[view - params.first_spot_view]
                              : params.version_limit) *
                        nearest / scale;
            } else if (above) {
                limit = params.version_above_limit / scale;
            } else {
                limit = params.version_shadow_limits[view - 1] / scale;
            }
            // Both passes run this same choice, so the counts and the instances always agree.
            const VersionChoice choice =
                choose_version(record, limit, view == 0 ? params.version_fade : 0.0);
            const uint drawn = choice.outgoing != choice.version ? 2 : 1;
            for (uint i = 0; i < drawn; ++i) {
                const uint args =
                    args_address(params, view, d, i == 0 ? choice.version : choice.outgoing);
                uint slot;
                pass.vegetation.InterlockedAdd(args + 4, 1, slot);
                if (pc.mode == kVegetationModeCount) {
                    continue;
                }
                slot += pass.vegetation.Load(args + 16);
                // scene_renderer::vegetation_output_offset.
                const uint slot_base = pass.vegetation.Load(record + kDrawSlotBase);
                const uint first_slot = view == 0 ? 2 * slot_base
                                                  : (view + 1) * params.slots_per_view + slot_base;
                const uint output = params.output_offset + (first_slot + slot) * kInstanceDataSize;
                // model = plant * part, column by column.
                for (uint column = 0; column < 4; ++column) {
                    const float4 part = asfloat(pass.vegetation.Load4(record + column * 16));
                    store_column(output + column * 16, plant0 * part.x + plant1 * part.y +
                                                           plant2 * part.z + plant3 * part.w);
                }
                store_column(output + 64, float4(1.0, 1.0, 1.0, 1.0));
                pass.vegetation.Store4(
                    output + 80,
                    uint4(params.entity_index, params.entity_generation,
                          kInstanceFlagFoliage | params.instance_flags,
                          foliage_word(fade, at_rest ? 0.0 : flexibility, choice.weight, i == 1)));
            }
        }
    }
}
