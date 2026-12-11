// vegetation_cull.comp.slang - ADR-0037 section 3 (0038:T003): the GPU culling of the stored
// plants. The vegetation buffer (set 1 binding 5, one storage range) holds the indirect arguments,
// the plant type and draw tables, the stored instances sorted by type and the culled output, at
// the byte offsets of the VegetationParams record (set 0 binding 18); its C++ twin is
// scene_renderer/vegetation_logic.{hpp,cpp}, whose maths this shader mirrors.
//
// Mode 0 (one thread per view and draw): writes every view's indirect arguments with no instance.
// Mode 1 (one thread per stored plant, push constant view): culls the plant for the view (its
// type's draw distance from the camera, shadow casters only for a cascade, its bounding sphere
// against the view's x/y planes and, for the main view, its depth planes) and, when visible,
// appends one InstanceData per part of its type to the part's draw: the slot comes from an atomic
// add on the draw's instance count, the model is translate * rotate_y(yaw) * scale * part, the
// colour white, the entity the vegetation's, the flags kInstanceFlagFoliage plus the record's
// instance flags and the reserved word the foliage word: the distance fade and the plant type's
// flexibility as two unorm16 (scene_renderer::pack_foliage_word, 0038:T003a).

#include "vegetation_params.slang"

[[vk::binding(18, 0)]]
StructuredBuffer<VegetationParams> vegetation_params;

[[vk::binding(5, 1)]]
RWByteAddressBuffer vegetation;

// Matches aurore::scene_renderer's VegetationCullPushConstants (16 B).
struct PushConstants {
    uint mode; // 0: reset the arguments, 1: cull for `view`
    uint view;
    uint _pad0;
    uint _pad1;
};

[[vk::push_constant]]
PushConstants pc;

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

// scene_renderer::pack_foliage_word's unorm16.
uint pack_unorm16(float value) {
    return uint(round(saturate(value) * 65535.0));
}

void store_column(uint address, float4 column) {
    vegetation.Store4(address, asuint(column));
}

[shader("compute")][numthreads(64, 1, 1)] void main(uint3 id : SV_DispatchThreadID) {
    const VegetationParams params = vegetation_params[0];
    if ((params.flags & kVegetationFlagActive) == 0) {
        return;
    }
    if (pc.mode == 0) {
        const uint total = params.view_count * params.draw_count;
        if (id.x >= total) {
            return;
        }
        const uint draw = id.x % params.draw_count;
        const uint record = params.draws_offset + draw * kVegetationDrawSize;
        const uint index_count = vegetation.Load(record + 68);
        const uint first_index = vegetation.Load(record + 72);
        // index count, instance count, first index, vertex offset, first instance.
        const uint address = params.args_offset + id.x * kDrawIndexedIndirectSize;
        vegetation.Store4(address, uint4(index_count, 0, first_index, 0));
        vegetation.Store(address + 16, 0);
        return;
    }

    if (id.x >= params.instance_count || pc.view >= params.view_count) {
        return;
    }
    const uint plant_address = params.instances_offset + id.x * kVegetationInstanceSize;
    const uint plant_type = vegetation.Load(plant_address);
    const float3 position = asfloat(vegetation.Load3(plant_address + 4));
    const float yaw = asfloat(vegetation.Load(plant_address + 16));
    const float scale = asfloat(vegetation.Load(plant_address + 20));

    const uint type_address = params.types_offset + plant_type * kVegetationTypeSize;
    const float draw_distance = asfloat(vegetation.Load(type_address));
    const uint cast_shadows = vegetation.Load(type_address + 4);
    const float radius = asfloat(vegetation.Load(type_address + 8));
    const uint first_draw = vegetation.Load(type_address + 12);
    const uint draw_count = vegetation.Load(type_address + 16);
    const float flexibility = asfloat(vegetation.Load(type_address + 28));

    if (pc.view > 0 && cast_shadows == 0) {
        return;
    }
    const float distance = length(position - params.camera_position.xyz);
    if (!(distance < draw_distance)) {
        return;
    }
    if (sphere_outside(params.view_projection[pc.view], position, radius * scale, pc.view == 0)) {
        return;
    }
    const float fade = fade_of(distance, draw_distance, params.camera_position.w);
    const uint foliage_word = pack_unorm16(fade) | (pack_unorm16(flexibility) << 16);

    // scene_renderer::vegetation_instance_model's plant matrix (columns).
    const float c = cos(yaw);
    const float s = sin(yaw);
    const float4 plant0 = float4(c * scale, 0.0, -s * scale, 0.0);
    const float4 plant1 = float4(0.0, scale, 0.0, 0.0);
    const float4 plant2 = float4(s * scale, 0.0, c * scale, 0.0);
    const float4 plant3 = float4(position, 1.0);

    for (uint d = first_draw; d < first_draw + draw_count; ++d) {
        const uint record = params.draws_offset + d * kVegetationDrawSize;
        const uint slot_base = vegetation.Load(record + 76);
        uint slot;
        const uint args = params.args_offset + (pc.view * params.draw_count + d) *
                                                   kDrawIndexedIndirectSize;
        vegetation.InterlockedAdd(args + 4, 1, slot);

        const uint output = params.output_offset +
                            (pc.view * params.slots_per_view + slot_base + slot) *
                                kInstanceDataSize;
        // model = plant * part, column by column.
        for (uint column = 0; column < 4; ++column) {
            const float4 part = asfloat(vegetation.Load4(record + column * 16));
            store_column(output + column * 16,
                         plant0 * part.x + plant1 * part.y + plant2 * part.z + plant3 * part.w);
        }
        store_column(output + 64, float4(1.0, 1.0, 1.0, 1.0));
        vegetation.Store4(output + 80, uint4(params.entity_index, params.entity_generation,
                                            kInstanceFlagFoliage | params.instance_flags,
                                            foliage_word));
    }
}
