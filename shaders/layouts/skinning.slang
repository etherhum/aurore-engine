// layouts/skinning.slang - the vertices that the joints of a model move (ADR-0057 Decision 4): the
// streams of a mesh as the compute pass reads and writes them, and the matrix of a joint.
import packed;

static const uint kSkinningGroupSize = 64; // vertices

struct SkinningAttributes {
    PackedFloat3 normal;
    float uv[2];
    float tangent[4]; // the handedness (w)
};

struct SkinningWeights {
    uint joints; // four indices, the first in the lowest byte
    float weights[4]; // their sum is 1
};

// The first three rows of an affine matrix.
struct SkinningJoint {
    float4 rows[3];
};

struct SkinningPushConstants {
    uint vertex_count;
    uint first_joint; // of this mesh, in the frame's joints
    uint _pad0;
    uint _pad1;
};
