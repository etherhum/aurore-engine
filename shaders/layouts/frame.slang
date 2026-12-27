// layouts/frame.slang - the push constants of the passes that draw the view.
import packed;

// The lit pipelines (textured_mesh, terrain and grass, every stage): the frame's reverse-Z camera
// and the draw's indices. Full at 128 B, the guaranteed range (KI-0004).
struct LitPushConstants {
    float4x4 view_projection;
    uint bindless_texture_index;
    uint material_index;
    uint _pad0;
    uint _pad1;
    PackedFloat3 camera_position;
    uint _pad2;
    PackedFloat3 camera_forward;
    float screen_width;
    float screen_height;
    float near_plane;
    float far_plane; // the clustered lights' far distance (cluster_range), not the camera's
};

// environment_background.frag.slang: the camera ray basis. A pixel at NDC (x, y) looks along
// forward + x * right_scaled - y * up_scaled (NDC y is down; the scaled axes carry tan(fov / 2) and
// the aspect ratio).
struct BackgroundPushConstants {
    PackedFloat3 forward;
    float _pad0;
    PackedFloat3 right_scaled;
    float _pad1;
    PackedFloat3 up_scaled;
    float _pad2;
};

// PostPushConstants::fog_flags: this frame's fog passes wrote the integrated volume (0036:T002).
static const uint kPostFogVolume = 1;
// The same for its clouds (ADR-0055).
static const uint kPostClouds = 2;
// The fog's volume also holds the clouds near the camera, and is drawn in front of everything else.
static const uint kPostNearClouds = 4;
// This frame drew particles (ADR-0056).
static const uint kPostParticles = 8;

// post_process.frag.slang: the inverse of the frame's view-projection (the lit shaders' matrix), the
// camera position, the target size in pixels and the camera's far plane (the distance the background
// is fogged to).
struct PostPushConstants {
    float4x4 inverse_view_projection;
    PackedFloat3 camera_position;
    uint fog_flags;
    float2 screen_size;
    float far_plane;
    float _pad0;
};
