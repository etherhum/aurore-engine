#pragma once

// CPU reference implementation of the GPU environment build (ADR-0023 section 3, 0024:T003):
// the same formulas as shaders/environment_{common,equirect_to_cube,cube_downsample,prefilter,
// brdf_lookup}.comp.slang in plain float code, used (a) by the tests against analytic cases and
// (b) by the throwaway real-hardware comparison of the T003 acceptance. Test code only: product
// code never includes it. A change to a shader formula changes this file.

#include <aurore/lighting/environment.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <glm/glm.hpp>
#include <numbers>
#include <span>
#include <vector>

namespace aurore::test::envref {

inline constexpr float kPi = std::numbers::pi_v<float>;

// float RGB texels of one equirect image, first scanline up.
struct Equirect {
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::vector<glm::vec3> texels;

    [[nodiscard]] glm::vec3 at(std::int64_t x, std::int64_t y) const {
        const auto cx = static_cast<std::size_t>(std::clamp<std::int64_t>(x, 0, width - 1));
        const auto cy = static_cast<std::size_t>(std::clamp<std::int64_t>(y, 0, height - 1));
        return texels[cy * width + cx];
    }
};

[[nodiscard]] inline Equirect make_equirect(std::span<const float> rgb, std::uint32_t width,
                                            std::uint32_t height) {
    Equirect image{.width = width, .height = height, .texels = {}};
    image.texels.reserve(static_cast<std::size_t>(width) * height);
    for (std::size_t i = 0; i < static_cast<std::size_t>(width) * height; ++i) {
        image.texels.emplace_back(lighting::sanitize_radiance(rgb[i * 3]),
                                  lighting::sanitize_radiance(rgb[i * 3 + 1]),
                                  lighting::sanitize_radiance(rgb[i * 3 + 2]));
    }
    return image;
}

// Bilinear, clamp-to-edge, texel centres at (i + 0.5) / size (the hardware sampler of the job).
[[nodiscard]] inline glm::vec3 sample_equirect(const Equirect& image, glm::vec2 uv) {
    const float px = uv.x * static_cast<float>(image.width) - 0.5F;
    const float py = uv.y * static_cast<float>(image.height) - 0.5F;
    const float fx = std::floor(px);
    const float fy = std::floor(py);
    const float tx = px - fx;
    const float ty = py - fy;
    const auto x0 = static_cast<std::int64_t>(fx);
    const auto y0 = static_cast<std::int64_t>(fy);
    const glm::vec3 top = glm::mix(image.at(x0, y0), image.at(x0 + 1, y0), tx);
    const glm::vec3 bottom = glm::mix(image.at(x0, y0 + 1), image.at(x0 + 1, y0 + 1), tx);
    return glm::mix(top, bottom, ty);
}

// Direction of texel point `st` of cube face `face` (Vulkan face order and sc/tc table); not
// normalised so that a point outside [0,1]^2 stays on the face's plane.
[[nodiscard]] inline glm::vec3 cube_face_plane_point(std::uint32_t face, glm::vec2 st) {
    const float sc = 2.0F * st.x - 1.0F;
    const float tc = 2.0F * st.y - 1.0F;
    switch (face) {
    case 0:
        return {1.0F, -tc, -sc};
    case 1:
        return {-1.0F, -tc, sc};
    case 2:
        return {sc, 1.0F, tc};
    case 3:
        return {sc, -1.0F, -tc};
    case 4:
        return {sc, -tc, 1.0F};
    default:
        return {-sc, -tc, -1.0F};
    }
}

[[nodiscard]] inline glm::vec3 cube_face_direction(std::uint32_t face, glm::vec2 st) {
    return glm::normalize(cube_face_plane_point(face, st));
}

struct FaceSt {
    std::uint32_t face = 0;
    glm::vec2 st{0.0F};
};

// The inverse (the hardware cube lookup): the face of the major axis and its [0,1]^2 coordinates.
[[nodiscard]] inline FaceSt direction_to_face_st(glm::vec3 d) {
    const glm::vec3 a = glm::abs(d);
    FaceSt out;
    float sc = 0.0F;
    float tc = 0.0F;
    float ma = 1.0F;
    if (a.x >= a.y && a.x >= a.z) {
        ma = a.x;
        out.face = d.x > 0.0F ? 0U : 1U;
        sc = d.x > 0.0F ? -d.z : d.z;
        tc = -d.y;
    } else if (a.y >= a.z) {
        ma = a.y;
        out.face = d.y > 0.0F ? 2U : 3U;
        sc = d.x;
        tc = d.y > 0.0F ? d.z : -d.z;
    } else {
        ma = a.z;
        out.face = d.z > 0.0F ? 4U : 5U;
        sc = d.z > 0.0F ? d.x : -d.x;
        tc = -d.y;
    }
    out.st = {0.5F * (sc / ma + 1.0F), 0.5F * (tc / ma + 1.0F)};
    return out;
}

// One mip level of a cube: six faces of size * size texels.
struct CubeLevel {
    std::uint32_t size = 0;
    std::vector<glm::vec3> texels;

    CubeLevel() = default;
    explicit CubeLevel(std::uint32_t edge)
        : size(edge), texels(static_cast<std::size_t>(edge) * edge * 6, glm::vec3(0.0F)) {}

    [[nodiscard]] glm::vec3& at(std::uint32_t face, std::uint32_t x, std::uint32_t y) {
        return texels[(static_cast<std::size_t>(face) * size + y) * size + x];
    }
    [[nodiscard]] const glm::vec3& at(std::uint32_t face, std::uint32_t x, std::uint32_t y) const {
        return texels[(static_cast<std::size_t>(face) * size + y) * size + x];
    }

    // Bilinear; a neighbour past a face edge is read from the face the direction leaves through
    // (the seamless filtering Vulkan guarantees, to within one texel at a corner).
    [[nodiscard]] glm::vec3 sample(glm::vec3 direction) const {
        const FaceSt fs = direction_to_face_st(direction);
        const float px = fs.st.x * static_cast<float>(size) - 0.5F;
        const float py = fs.st.y * static_cast<float>(size) - 0.5F;
        const float fx = std::floor(px);
        const float fy = std::floor(py);
        const float tx = px - fx;
        const float ty = py - fy;
        const auto texel = [&](std::int64_t x, std::int64_t y) -> glm::vec3 {
            if (x >= 0 && y >= 0 && x < static_cast<std::int64_t>(size) &&
                y < static_cast<std::int64_t>(size)) {
                return at(fs.face, static_cast<std::uint32_t>(x), static_cast<std::uint32_t>(y));
            }
            const glm::vec2 st{(static_cast<float>(x) + 0.5F) / static_cast<float>(size),
                               (static_cast<float>(y) + 0.5F) / static_cast<float>(size)};
            const FaceSt other = direction_to_face_st(cube_face_plane_point(fs.face, st));
            const auto ox = std::clamp<std::int64_t>(
                static_cast<std::int64_t>(other.st.x * static_cast<float>(size)), 0, size - 1);
            const auto oy = std::clamp<std::int64_t>(
                static_cast<std::int64_t>(other.st.y * static_cast<float>(size)), 0, size - 1);
            return at(other.face, static_cast<std::uint32_t>(ox), static_cast<std::uint32_t>(oy));
        };
        const auto x0 = static_cast<std::int64_t>(fx);
        const auto y0 = static_cast<std::int64_t>(fy);
        const glm::vec3 top = glm::mix(texel(x0, y0), texel(x0 + 1, y0), tx);
        const glm::vec3 bottom = glm::mix(texel(x0, y0 + 1), texel(x0 + 1, y0 + 1), tx);
        return glm::mix(top, bottom, ty);
    }
};

// The full mip chain of a cube.
struct CubeChain {
    std::vector<CubeLevel> levels;

    // Trilinear, `lod` clamped to the chain.
    [[nodiscard]] glm::vec3 sample(glm::vec3 direction, float lod) const {
        const float clamped = std::clamp(lod, 0.0F, static_cast<float>(levels.size() - 1));
        const auto lower = static_cast<std::size_t>(std::floor(clamped));
        const std::size_t upper = std::min(lower + 1, levels.size() - 1);
        const float t = clamped - static_cast<float>(lower);
        const glm::vec3 a = levels[lower].sample(direction);
        return t == 0.0F ? a : glm::mix(a, levels[upper].sample(direction), t);
    }
};

// equirect_to_cube + cube_downsample: mip 0 samples the equirect at every texel direction, each
// further mip averages 2 x 2 texels, down to 1 x 1.
[[nodiscard]] inline CubeChain build_source_cube(const Equirect& image, std::uint32_t face_size) {
    CubeChain chain;
    CubeLevel base(face_size);
    for (std::uint32_t face = 0; face < 6; ++face) {
        for (std::uint32_t y = 0; y < face_size; ++y) {
            for (std::uint32_t x = 0; x < face_size; ++x) {
                const glm::vec2 st{(static_cast<float>(x) + 0.5F) / static_cast<float>(face_size),
                                   (static_cast<float>(y) + 0.5F) / static_cast<float>(face_size)};
                base.at(face, x, y) = sample_equirect(
                    image, glm::vec2(lighting::equirect_uv(cube_face_direction(face, st))));
            }
        }
    }
    chain.levels.push_back(std::move(base));
    while (chain.levels.back().size > 1) {
        const CubeLevel& previous = chain.levels.back();
        CubeLevel next(previous.size / 2);
        for (std::uint32_t face = 0; face < 6; ++face) {
            for (std::uint32_t y = 0; y < next.size; ++y) {
                for (std::uint32_t x = 0; x < next.size; ++x) {
                    next.at(face, x, y) = 0.25F * (previous.at(face, 2 * x, 2 * y) +
                                                   previous.at(face, 2 * x + 1, 2 * y) +
                                                   previous.at(face, 2 * x, 2 * y + 1) +
                                                   previous.at(face, 2 * x + 1, 2 * y + 1));
                }
            }
        }
        chain.levels.push_back(std::move(next));
    }
    return chain;
}

[[nodiscard]] inline glm::vec2 hammersley(std::uint32_t i, std::uint32_t count) {
    std::uint32_t bits = i;
    bits = (bits << 16U) | (bits >> 16U);
    bits = ((bits & 0x55555555U) << 1U) | ((bits & 0xAAAAAAAAU) >> 1U);
    bits = ((bits & 0x33333333U) << 2U) | ((bits & 0xCCCCCCCCU) >> 2U);
    bits = ((bits & 0x0F0F0F0FU) << 4U) | ((bits & 0xF0F0F0F0U) >> 4U);
    bits = ((bits & 0x00FF00FFU) << 8U) | ((bits & 0xFF00FF00U) >> 8U);
    return {(static_cast<float>(i) + 0.5F) / static_cast<float>(count),
            static_cast<float>(bits) * 2.3283064365386963e-10F};
}

[[nodiscard]] inline float distribution_ggx(float n_dot_h, float a) {
    const float a2 = a * a;
    const float d = n_dot_h * n_dot_h * (a2 - 1.0F) + 1.0F;
    return a2 / (kPi * d * d);
}

[[nodiscard]] inline glm::vec3 importance_sample_ggx(glm::vec2 xi, float a, glm::vec3 n) {
    const float phi = 2.0F * kPi * xi.x;
    const float cos_theta = std::sqrt((1.0F - xi.y) / (1.0F + (a * a - 1.0F) * xi.y));
    const float sin_theta = std::sqrt(std::max(0.0F, 1.0F - cos_theta * cos_theta));
    const glm::vec3 up =
        std::abs(n.z) < 0.999F ? glm::vec3(0.0F, 0.0F, 1.0F) : glm::vec3(1.0F, 0.0F, 0.0F);
    const glm::vec3 tangent = glm::normalize(glm::cross(up, n));
    const glm::vec3 bitangent = glm::cross(n, tangent);
    return tangent * (sin_theta * std::cos(phi)) + bitangent * (sin_theta * std::sin(phi)) +
           n * cos_theta;
}

// environment_prefilter.comp.slang for one level of `face_size`: roughness 0 box-samples the source
// at the matching mip, otherwise pre-filtered importance sampling of GGX with N = V = R. A
// `texel_stride` above 1 computes only the texels whose x and y are multiples of it (the others
// stay zero), for a cheaper spot comparison against the GPU.
[[nodiscard]] inline CubeLevel prefilter_level(const CubeChain& source, std::uint32_t face_size,
                                               float roughness, std::uint32_t sample_count,
                                               std::uint32_t texel_stride = 1) {
    CubeLevel out(face_size);
    const auto source_size = static_cast<float>(source.levels.front().size);
    const auto max_lod = static_cast<float>(source.levels.size() - 1);
    const float a = roughness * roughness;
    const float texel_solid_angle = 4.0F * kPi / (6.0F * source_size * source_size);
    for (std::uint32_t face = 0; face < 6; ++face) {
        for (std::uint32_t y = 0; y < face_size; ++y) {
            for (std::uint32_t x = 0; x < face_size; ++x) {
                if (x % texel_stride != 0 || y % texel_stride != 0) {
                    continue;
                }
                const glm::vec2 st{(static_cast<float>(x) + 0.5F) / static_cast<float>(face_size),
                                   (static_cast<float>(y) + 0.5F) / static_cast<float>(face_size)};
                const glm::vec3 n = cube_face_direction(face, st);
                if (roughness <= 0.0F) {
                    const float lod = std::clamp(
                        std::log2(source_size / static_cast<float>(face_size)), 0.0F, max_lod);
                    out.at(face, x, y) = source.sample(n, lod);
                    continue;
                }
                glm::vec3 sum(0.0F);
                float weight = 0.0F;
                for (std::uint32_t i = 0; i < sample_count; ++i) {
                    const glm::vec3 h = importance_sample_ggx(hammersley(i, sample_count), a, n);
                    const float n_dot_h = glm::dot(n, h);
                    const glm::vec3 l = 2.0F * n_dot_h * h - n;
                    const float n_dot_l = glm::dot(n, l);
                    if (n_dot_l > 0.0F) {
                        const float pdf = distribution_ggx(n_dot_h, a) * 0.25F;
                        const float sample_solid_angle =
                            1.0F / (static_cast<float>(sample_count) * pdf);
                        const float lod = std::clamp(
                            0.5F * std::log2(sample_solid_angle / texel_solid_angle) + 1.0F, 0.0F,
                            max_lod);
                        sum += source.sample(l, lod) * n_dot_l;
                        weight += n_dot_l;
                    }
                }
                out.at(face, x, y) = sum / std::max(weight, 1e-6F);
            }
        }
    }
    return out;
}

// environment_brdf_lookup.comp.slang: (scale, bias) per texel, row y = roughness, column x = NoV.
// A `texel_stride` above 1 computes only the texels whose x and y are multiples of it.
[[nodiscard]] inline std::vector<glm::vec2>
brdf_lookup(std::uint32_t size, std::uint32_t sample_count, std::uint32_t texel_stride = 1) {
    std::vector<glm::vec2> out(static_cast<std::size_t>(size) * size);
    const auto smith = [](float n_dot_x, float k) { return n_dot_x / (n_dot_x * (1.0F - k) + k); };
    for (std::uint32_t y = 0; y < size; ++y) {
        for (std::uint32_t x = 0; x < size; ++x) {
            if (x % texel_stride != 0 || y % texel_stride != 0) {
                continue;
            }
            const float n_dot_v = (static_cast<float>(x) + 0.5F) / static_cast<float>(size);
            const float roughness = (static_cast<float>(y) + 0.5F) / static_cast<float>(size);
            const float a = roughness * roughness;
            const float k = a * 0.5F;
            const glm::vec3 v(std::sqrt(1.0F - n_dot_v * n_dot_v), 0.0F, n_dot_v);
            const glm::vec3 n(0.0F, 0.0F, 1.0F);
            float scale = 0.0F;
            float bias = 0.0F;
            for (std::uint32_t i = 0; i < sample_count; ++i) {
                const glm::vec3 h = importance_sample_ggx(hammersley(i, sample_count), a, n);
                const glm::vec3 l = 2.0F * glm::dot(v, h) * h - v;
                const float n_dot_l = std::clamp(l.z, 0.0F, 1.0F);
                const float n_dot_h = std::clamp(h.z, 0.0F, 1.0F);
                const float v_dot_h = std::clamp(glm::dot(v, h), 0.0F, 1.0F);
                if (n_dot_l > 0.0F) {
                    const float g = smith(n_dot_v, k) * smith(n_dot_l, k);
                    const float g_vis = g * v_dot_h / (n_dot_h * n_dot_v);
                    const float fc = std::pow(1.0F - v_dot_h, 5.0F);
                    scale += (1.0F - fc) * g_vis;
                    bias += fc * g_vis;
                }
            }
            out[static_cast<std::size_t>(y) * size + x] = {scale / static_cast<float>(sample_count),
                                                           bias / static_cast<float>(sample_count)};
        }
    }
    return out;
}

} // namespace aurore::test::envref
