// environment_common.slang - maths shared by the environment build's compute shaders (ADR-0023
// section 3, 0024:T003). Included (never compiled alone). The CPU reference implementation of the
// same formulas lives in tests/environment_reference.hpp and the live GPU-versus-reference
// comparison is the acceptance of 0024:T003, so a change here changes both.

static const float kPi = 3.14159265358979323846;

// Direction <-> equirect (the equirect source is 2:1, the first scanline is up). World frame: y up,
// the centre of the image looks down -z, +x is to its right. Mirrors
// aurore::lighting::equirect_direction / equirect_uv.
float2 equirect_uv(float3 d) {
    return float2(0.5 + atan2(d.x, -d.z) / (2.0 * kPi), 0.5 - asin(clamp(d.y, -1.0, 1.0)) / kPi);
}

// The direction of the centre of texel `st` (in [0,1]^2, t downwards) of cube face `face`, in the
// Vulkan face order +X, -X, +Y, -Y, +Z, -Z and its sc/tc table, so a texel written here is the one
// a hardware cube sample of the same direction reads back.
float3 cube_face_direction(uint face, float2 st) {
    const float sc = 2.0 * st.x - 1.0;
    const float tc = 2.0 * st.y - 1.0;
    float3 d;
    switch (face) {
    case 0:
        d = float3(1.0, -tc, -sc);
        break;
    case 1:
        d = float3(-1.0, -tc, sc);
        break;
    case 2:
        d = float3(sc, 1.0, tc);
        break;
    case 3:
        d = float3(sc, -1.0, -tc);
        break;
    case 4:
        d = float3(sc, -tc, 1.0);
        break;
    default:
        d = float3(-sc, -tc, -1.0);
        break;
    }
    return normalize(d);
}

// Van der Corput radical inverse in base 2; with i / count it is the Hammersley point set.
float2 hammersley(uint i, uint count) {
    return float2((float(i) + 0.5) / float(count), float(reversebits(i)) * 2.3283064365386963e-10);
}

// GGX normal distribution; `a` is alpha = perceptual roughness squared.
float distribution_ggx(float n_dot_h, float a) {
    const float a2 = a * a;
    const float d = n_dot_h * n_dot_h * (a2 - 1.0) + 1.0;
    return a2 / (kPi * d * d);
}

// A half vector distributed like D * NoH around `n` (Karis, importance sampling of GGX).
float3 importance_sample_ggx(float2 xi, float a, float3 n) {
    const float phi = 2.0 * kPi * xi.x;
    const float cos_theta = sqrt((1.0 - xi.y) / (1.0 + (a * a - 1.0) * xi.y));
    const float sin_theta = sqrt(max(0.0, 1.0 - cos_theta * cos_theta));
    const float3 up = abs(n.z) < 0.999 ? float3(0.0, 0.0, 1.0) : float3(1.0, 0.0, 0.0);
    const float3 tangent = normalize(cross(up, n));
    const float3 bitangent = cross(n, tangent);
    return tangent * (sin_theta * cos(phi)) + bitangent * (sin_theta * sin(phi)) + n * cos_theta;
}
