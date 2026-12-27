// layouts/leaves.slang - the leaves that fall from the trees near the camera (ADR-0056 Decision 5):
// one slot of their buffer and the frame's record. Lengths in metres, +y up.

static const uint kLeafGroupSize = 64; // threads of the simulation
static const uint kMaxLeafCrowns = 256; // of a frame

// Leaf::state. A slot goes through them in this order; a gust takes a lying leaf back to flying.
static const uint kLeafNew = 0;     // a buffer of zeros starts here
static const uint kLeafWaiting = 1; // for its place in a crown
static const uint kLeafHanging = 2;
static const uint kLeafFlying = 3;
static const uint kLeafLying = 4;

// The first 48 bytes are what the drawing reads.
struct Leaf {
    float3 position;
    float size;      // its length as drawn; 0 is not drawn
    float4 rotation; // a quaternion: x along the midrib, z out of the upper side
    float3 color;    // linear albedo
    uint seed;       // of its shape
    float3 velocity; // m/s
    float left;      // s, until the state ends: waiting, hanging, lying, and flying under a roof,
                     // else 0 in the air
    uint state;      // kLeaf*
    uint lives;      // counts its beginnings and landings, each with its own chances
    float age;       // s, in the air or on the ground
    float lift;      // what is left of the gust that raised it, or on the ground of its return at the
                     // end of the range, from 1 to 0
};

// The part of a tree that leaves fall from: an upright ellipsoid.
struct LeafCrown {
    float3 center;
    float half_width;
    float half_height;
    float share; // of all the area, up to and with this crown: 1 for the last
    float2 _pad0;
};

// LeafParams::flags.
static const uint kLeavesSpread = 1; // all start anew, most of them on the ground

struct LeafParams {
    float3 camera_position;
    float time; // s, the wind's clock (scene_renderer::wind_time_seconds)
    float3 wind; // m/s
    float gustiness;
    float3 color_first;
    float time_step; // s
    float3 color_second;
    float in_use; // slots, the last one in part
    uint births;  // the slots that begin again: no more than the crowns have leaves for
    uint crown_count;
    uint flags; // kLeaves*
    uint _pad0;
    float3 feet; // of the character
    float feet_radius; // 0 without one
    float2 feet_velocity; // x and z, m/s
    float2 _pad1;
};

// LitPushConstants::material_index of leaves.frag.slang.
static const uint kLeavesLit = 0;
static const uint kLeavesUnlit = 1; // the editor's Unlit view
