// layouts/cover.slang - the map from above (ADR-0056 Decision 3): the depth of the highest surface
// around the camera, seen straight down. Lengths in metres, +y up.

// CoverParams::flags.
static const uint kCoverReadable = 1; // the map holds this frame's surroundings

struct CoverParams {
    float2 center;        // x and z of the map's centre
    float inverse_extent; // 1 / the map's side
    float top;            // the height of a depth of 0
    float depth_range;    // from there down to a depth of 1, where there is no surface
    uint flags;           // kCover*
    uint size;            // texels per side
    float wetness; // of the surfaces under the open sky, [0, 1]; also without a readable map
};

// cover_view.frag.slang.
struct CoverViewPushConstants {
    CoverParams cover;
    float2 screen_size; // pixels
    float height;       // the middle grey's
    float _pad0;
};
