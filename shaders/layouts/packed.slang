// layouts/packed.slang - a three-float vector with one layout in every shader format.
//
// A float3 in a push-constant record takes 12 bytes in SPIR-V and 16 in Metal, so the fields after it
// move (KI-0026). PackedFloat3 takes 12 bytes, aligned to 4, in both. Use it for every float3 of a
// push-constant record and write the pads that keep it 16-byte aligned in C++. Records of storage
// buffers agree already and keep float3.
//
// Shaders read it through `.xyz`. The C++ generator (tools/gpu_layout_gen) writes it as float[3].
struct PackedFloat3 {
    float x;
    float y;
    float z;
    property float3 xyz {
        get { return float3(x, y, z); }
    }
};
