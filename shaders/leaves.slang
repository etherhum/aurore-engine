// leaves.slang - the shape of a leaf (ADR-0056 Decision 5), and what its two stages share. Included,
// never compiled alone.

// A leaf is a strip of cross-sections from its stalk to its tip, each with a left edge, the midrib
// and a right edge (scene_renderer::kLeafSections).
static const uint kLeafSections = 7;

struct LeafVertex {
    float4 position : SV_Position;
    float2 place : TEXCOORD0; // along the midrib from 0 to 1, and across from -1 to 1
    float3 world_position : TEXCOORD1;
    float3 world_normal : NORMAL0;
    nointerpolation float3 color : COLOR0;
};
