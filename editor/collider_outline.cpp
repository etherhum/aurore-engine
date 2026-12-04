#include "collider_outline.hpp"

#include <array>
#include <cmath>
#include <glm/geometric.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/quaternion.hpp>
#include <initializer_list>
#include <variant>

namespace aurore::editor {

namespace {

bool finite_vec(const core::Vec3& v) noexcept {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

bool positive_finite(float v) noexcept {
    return std::isfinite(v) && v > 0.0F;
}

// `segments` segments from axis_u (angle 0) towards axis_v over `sweep` radians.
void append_arc(std::vector<WorldSegment>& out, const core::Vec3& center, const core::Vec3& axis_u,
                const core::Vec3& axis_v, float radius, float sweep, int segments) {
    core::Vec3 previous = center + axis_u * radius;
    for (int i = 1; i <= segments; ++i) {
        const float angle = sweep * static_cast<float>(i) / static_cast<float>(segments);
        const core::Vec3 next =
            center + (axis_u * std::cos(angle) + axis_v * std::sin(angle)) * radius;
        out.push_back({previous, next});
        previous = next;
    }
}

void append_circle(std::vector<WorldSegment>& out, const core::Vec3& center,
                   const core::Vec3& axis_u, const core::Vec3& axis_v, float radius) {
    append_arc(out, center, axis_u, axis_v, radius, glm::two_pi<float>(), kSphereCircleSegments);
}

} // namespace

ColliderPose collider_pose(const core::Mat4& world) noexcept {
    ColliderPose pose;
    pose.position = core::Vec3(world[3]);
    core::Vec3 x(world[0]);
    core::Vec3 y(world[1]);
    core::Vec3 z(world[2]);
    const float lx = glm::length(x);
    const float ly = glm::length(y);
    const float lz = glm::length(z);
    if (!(lx > 0.0F) || !(ly > 0.0F) || !(lz > 0.0F) || !std::isfinite(lx + ly + lz)) {
        return pose;
    }
    x /= lx;
    y /= ly;
    z /= lz;
    if (glm::dot(glm::cross(x, y), z) < 0.0F) {
        x = -x; // a mirrored matrix: keep a right-handed frame
    }
    pose.rotation = glm::normalize(glm::quat_cast(glm::mat3(x, y, z)));
    return pose;
}

std::vector<WorldSegment> collider_outline_segments(const ecs::Collider& collider,
                                                    const ColliderPose& pose) {
    std::vector<WorldSegment> out;
    const float rotation_length = glm::length(pose.rotation);
    if (!finite_vec(collider.center) || !finite_vec(pose.position) ||
        !std::isfinite(rotation_length) || !(rotation_length > 0.0F)) {
        return out;
    }
    const glm::quat rotation = pose.rotation / rotation_length;
    const core::Vec3 center = pose.position + rotation * collider.center;
    const core::Vec3 ax = rotation * core::Vec3(1.0F, 0.0F, 0.0F);
    const core::Vec3 ay = rotation * core::Vec3(0.0F, 1.0F, 0.0F);
    const core::Vec3 az = rotation * core::Vec3(0.0F, 0.0F, 1.0F);

    if (const auto* box = std::get_if<physics::BoxShape>(&collider.shape)) {
        const core::Vec3 h = box->half_extents;
        if (!finite_vec(h) || !positive_finite(h.x) || !positive_finite(h.y) ||
            !positive_finite(h.z)) {
            return out;
        }
        std::array<core::Vec3, 8> corners{};
        for (int i = 0; i < 8; ++i) {
            const float sx = (i & 1) != 0 ? 1.0F : -1.0F;
            const float sy = (i & 2) != 0 ? 1.0F : -1.0F;
            const float sz = (i & 4) != 0 ? 1.0F : -1.0F;
            corners[static_cast<std::size_t>(i)] =
                center + ax * (sx * h.x) + ay * (sy * h.y) + az * (sz * h.z);
        }
        out.reserve(kBoxEdgeCount);
        for (int i = 0; i < 8; ++i) {
            for (int bit = 1; bit <= 4; bit <<= 1) {
                if ((i & bit) == 0) { // each edge once, from its low corner
                    out.push_back({corners[static_cast<std::size_t>(i)],
                                   corners[static_cast<std::size_t>(i | bit)]});
                }
            }
        }
    } else if (const auto* sphere = std::get_if<physics::SphereShape>(&collider.shape)) {
        if (!positive_finite(sphere->radius)) {
            return out;
        }
        out.reserve(3 * kSphereCircleSegments);
        append_circle(out, center, ax, ay, sphere->radius);
        append_circle(out, center, ay, az, sphere->radius);
        append_circle(out, center, az, ax, sphere->radius);
    }
    return out;
}

std::vector<WorldSegment> character_outline_segments(const ecs::CharacterController& controller,
                                                     const core::Vec3& feet) {
    std::vector<WorldSegment> out;
    const float radius = controller.radius;
    const float height = controller.height;
    if (!finite_vec(feet) || !positive_finite(radius) || !std::isfinite(height) ||
        height < 2.0F * radius) {
        return out;
    }
    const core::Vec3 x(1.0F, 0.0F, 0.0F);
    const core::Vec3 y(0.0F, 1.0F, 0.0F);
    const core::Vec3 z(0.0F, 0.0F, 1.0F);
    const core::Vec3 bottom = feet + y * radius;
    const core::Vec3 top = feet + y * (height - radius);
    out.reserve(kCapsuleSegmentCount);
    append_circle(out, bottom, x, z, radius);
    append_circle(out, top, x, z, radius);
    for (const core::Vec3& side : {x, -x, z, -z}) {
        out.push_back({bottom + side * radius, top + side * radius});
    }
    const float half_turn = glm::pi<float>();
    append_arc(out, bottom, x, -y, radius, half_turn, kCapsuleArcSegments);
    append_arc(out, bottom, z, -y, radius, half_turn, kCapsuleArcSegments);
    append_arc(out, top, x, y, radius, half_turn, kCapsuleArcSegments);
    append_arc(out, top, z, y, radius, half_turn, kCapsuleArcSegments);
    return out;
}

std::optional<ScreenSegment> project_outline_segment(const WorldSegment& segment,
                                                     const core::Mat4& view,
                                                     const core::Mat4& projection,
                                                     const OutlineRect& rect) {
    if (!(rect.width > 0.0F) || !(rect.height > 0.0F) || !finite_vec(segment.a) ||
        !finite_vec(segment.b)) {
        return std::nullopt;
    }
    core::Vec3 a = core::Vec3(view * glm::vec4(segment.a, 1.0F));
    core::Vec3 b = core::Vec3(view * glm::vec4(segment.b, 1.0F));
    // The camera looks down -Z: a point is in front when its view-space z is below -near.
    const float limit = -kOutlineNearDistance;
    const bool a_in = a.z <= limit;
    const bool b_in = b.z <= limit;
    if (!a_in && !b_in) {
        return std::nullopt;
    }
    if (a_in != b_in) {
        const float t = (limit - a.z) / (b.z - a.z);
        const core::Vec3 cut = a + (b - a) * t;
        (a_in ? b : a) = cut;
    }
    const auto to_screen = [&](const core::Vec3& p, float& sx, float& sy) {
        const glm::vec4 clip = projection * glm::vec4(p, 1.0F);
        const float ndc_x = clip.x / clip.w;
        const float ndc_y = clip.y / clip.w;
        sx = rect.x + (ndc_x * 0.5F + 0.5F) * rect.width;
        sy = rect.y + (ndc_y * 0.5F + 0.5F) * rect.height;
    };
    ScreenSegment out;
    to_screen(a, out.ax, out.ay);
    to_screen(b, out.bx, out.by);
    if (!std::isfinite(out.ax + out.ay + out.bx + out.by)) {
        return std::nullopt;
    }
    return out;
}

} // namespace aurore::editor
