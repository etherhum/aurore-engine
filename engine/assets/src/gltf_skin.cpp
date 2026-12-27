// The skeleton, the weights and the clips of a skinned glTF model (ADR-0057).

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <set>
#include <string_view>
#include <type_traits>
#include <utility>

#include "gltf_reader.hpp"

namespace aurore::assets::gltf {

namespace {

// Component `index` of an element: a float, or an integer that stands for [0, 1] or [-1, 1].
float read_component(const std::uint8_t* element, int component_type, std::size_t index) {
    switch (component_type) {
    case TINYGLTF_COMPONENT_TYPE_UNSIGNED_BYTE:
        return static_cast<float>(element[index]) / 255.0F;
    case TINYGLTF_COMPONENT_TYPE_BYTE:
        return std::max(static_cast<float>(load_unaligned<std::int8_t>(element + index)) / 127.0F,
                        -1.0F);
    case TINYGLTF_COMPONENT_TYPE_UNSIGNED_SHORT:
        return static_cast<float>(load_unaligned<std::uint16_t>(element + (index * 2))) / 65535.0F;
    case TINYGLTF_COMPONENT_TYPE_SHORT:
        return std::max(static_cast<float>(load_unaligned<std::int16_t>(element + (index * 2))) /
                            32767.0F,
                        -1.0F);
    default:
        return load_unaligned<float>(element + (index * 4));
    }
}

std::size_t component_size(int component_type) {
    switch (component_type) {
    case TINYGLTF_COMPONENT_TYPE_UNSIGNED_BYTE:
    case TINYGLTF_COMPONENT_TYPE_BYTE:
        return 1;
    case TINYGLTF_COMPONENT_TYPE_UNSIGNED_SHORT:
    case TINYGLTF_COMPONENT_TYPE_SHORT:
        return 2;
    default:
        return 4;
    }
}

std::vector<core::Mat4> read_inverse_binds(const std::filesystem::path& path,
                                           const tinygltf::Model& model,
                                           const tinygltf::Skin& skin) {
    if (skin.inverseBindMatrices < 0) {
        return std::vector<core::Mat4>(skin.joints.size(), core::Mat4{1.0F});
    }
    constexpr const char* kWhat = "inverseBindMatrices";
    const tinygltf::Accessor& accessor = get_accessor(path, model, skin.inverseBindMatrices, kWhat);
    if (accessor.type != TINYGLTF_TYPE_MAT4 ||
        accessor.componentType != TINYGLTF_COMPONENT_TYPE_FLOAT) {
        fail(ImportErrorKind::Malformed, path, "inverseBindMatrices must be a float MAT4 accessor");
    }
    const AccessorSpan span = accessor_span(path, model, skin.inverseBindMatrices, 64, kWhat);
    if (span.count < skin.joints.size()) {
        fail(ImportErrorKind::Malformed, path,
             "a skin has " + std::to_string(skin.joints.size()) + " joints but " +
                 std::to_string(span.count) + " inverse bind matrices");
    }
    std::vector<core::Mat4> matrices(skin.joints.size());
    for (std::size_t i = 0; i < matrices.size(); ++i) {
        // Both are column-major.
        matrices[i] = load_unaligned<core::Mat4>(span.data + (span.stride * i));
        if (!core::is_finite(matrices[i])) {
            fail(ImportErrorKind::Malformed, path,
                 "inverse bind matrix " + std::to_string(i) + " is not finite");
        }
    }
    return matrices;
}

} // namespace

Skin read_skin(const std::filesystem::path& path, const tinygltf::Model& model, int index,
               const SkinNodes& nodes) {
    if (index < 0 || static_cast<std::size_t>(index) >= model.skins.size()) {
        fail(ImportErrorKind::Malformed, path,
             "a node references skin " + std::to_string(index) + ", which does not exist");
    }
    const tinygltf::Skin& source = model.skins[static_cast<std::size_t>(index)];
    if (source.joints.empty()) {
        fail(ImportErrorKind::Malformed, path, "a skin has no joints");
    }

    // The joints and every node above them.
    std::vector<bool> used(nodes.nodes.size(), false);
    std::vector<std::size_t> outputs;
    outputs.reserve(source.joints.size());
    for (const int joint : source.joints) {
        const std::int32_t output =
            joint >= 0 && static_cast<std::size_t>(joint) < nodes.output_of.size()
                ? nodes.output_of[static_cast<std::size_t>(joint)]
                : -1;
        if (output < 0) {
            fail(ImportErrorKind::Malformed, path,
                 "joint node " + std::to_string(joint) + " is not part of the scene");
        }
        outputs.push_back(static_cast<std::size_t>(output));
        for (std::int32_t node = output; node >= 0 && !used[static_cast<std::size_t>(node)];
             node = nodes.nodes[static_cast<std::size_t>(node)].parent) {
            used[static_cast<std::size_t>(node)] = true;
        }
    }
    const auto count = static_cast<std::size_t>(std::ranges::count(used, true));
    if (count > animation::kMaxJoints) {
        fail(ImportErrorKind::Skin, path,
             "the skeleton has " + std::to_string(count) + " joints, more than " +
                 std::to_string(animation::kMaxJoints));
    }

    Skin skin;
    skin.joint_of_node.assign(nodes.nodes.size(), -1);
    for (std::size_t n = 0; n < nodes.nodes.size(); ++n) {
        if (!used[n]) {
            continue;
        }
        const ModelNode& node = nodes.nodes[n];
        skin.joint_of_node[n] = static_cast<std::int32_t>(skin.skeleton.joints.size());
        skin.skeleton.joints.push_back(
            {.name = node.name,
             .parent =
                 node.parent < 0 ? -1 : skin.joint_of_node[static_cast<std::size_t>(node.parent)],
             .rest = {.translation = node.translation,
                      .rotation = node.rotation,
                      .scale = node.scale},
             .inverse_bind = core::Mat4{1.0F}});
    }
    for (const std::size_t output : outputs) {
        skin.joint_of.push_back(static_cast<std::uint8_t>(skin.joint_of_node[output]));
    }

    // The mesh is stored as it was bound, placed where the topmost joint rests. A model whose nodes
    // are posed otherwise still moves right: the matrices below know the stored pose.
    const std::vector<core::Mat4> inverse_binds = read_inverse_binds(path, model, source);
    const auto top = static_cast<std::size_t>(
        std::distance(skin.joint_of.begin(), std::ranges::min_element(skin.joint_of)));
    skin.to_model =
        animation::rest_matrices(skin.skeleton)[skin.joint_of[top]] * inverse_binds[top];
    const core::Mat4 from_model = glm::inverse(skin.to_model);
    if (!core::is_finite(skin.to_model) || !core::is_finite(from_model)) {
        fail(ImportErrorKind::Malformed, path,
             "joint '" + skin.skeleton.joints[skin.joint_of[top]].name +
                 "' has a scale of zero or an unusable inverse bind matrix");
    }
    for (std::size_t i = 0; i < inverse_binds.size(); ++i) {
        skin.skeleton.joints[skin.joint_of[i]].inverse_bind = inverse_binds[i] * from_model;
    }
    return skin;
}

std::vector<MeshSkinVertex> read_skin_vertices(const std::filesystem::path& path,
                                               const tinygltf::Model& model,
                                               const tinygltf::Primitive& primitive,
                                               std::size_t vertex_count, const Skin& skin) {
    const auto joints_it = primitive.attributes.find("JOINTS_0");
    const auto weights_it = primitive.attributes.find("WEIGHTS_0");
    if (joints_it == primitive.attributes.end() || weights_it == primitive.attributes.end()) {
        fail(ImportErrorKind::InvalidAttribute, path,
             "a primitive of a skinned mesh has no JOINTS_0 or no WEIGHTS_0");
    }
    const tinygltf::Accessor& joints = get_accessor(path, model, joints_it->second, "JOINTS_0");
    if (joints.type != TINYGLTF_TYPE_VEC4 ||
        (joints.componentType != TINYGLTF_COMPONENT_TYPE_UNSIGNED_BYTE &&
         joints.componentType != TINYGLTF_COMPONENT_TYPE_UNSIGNED_SHORT)) {
        fail(ImportErrorKind::InvalidAttribute, path,
             "JOINTS_0 must be an unsigned byte or short VEC4 accessor");
    }
    const tinygltf::Accessor& weights = get_accessor(path, model, weights_it->second, "WEIGHTS_0");
    const bool integer_weights = weights.componentType == TINYGLTF_COMPONENT_TYPE_UNSIGNED_BYTE ||
                                 weights.componentType == TINYGLTF_COMPONENT_TYPE_UNSIGNED_SHORT;
    if (weights.type != TINYGLTF_TYPE_VEC4 ||
        (weights.componentType != TINYGLTF_COMPONENT_TYPE_FLOAT &&
         !(integer_weights && weights.normalized))) {
        fail(ImportErrorKind::InvalidAttribute, path,
             "WEIGHTS_0 must be a float or normalized unsigned byte or short VEC4 accessor");
    }
    const std::size_t joint_size = component_size(joints.componentType);
    const AccessorSpan joint_span =
        accessor_span(path, model, joints_it->second, joint_size * 4, "JOINTS_0");
    const AccessorSpan weight_span = accessor_span(
        path, model, weights_it->second, component_size(weights.componentType) * 4, "WEIGHTS_0");
    if (joint_span.count != vertex_count || weight_span.count != vertex_count) {
        fail(ImportErrorKind::InvalidAttribute, path,
             "JOINTS_0 or WEIGHTS_0 has another number of elements than POSITION");
    }

    std::vector<MeshSkinVertex> vertices(vertex_count);
    for (std::size_t v = 0; v < vertex_count; ++v) {
        const std::uint8_t* joint_data = joint_span.data + (joint_span.stride * v);
        const std::uint8_t* weight_data = weight_span.data + (weight_span.stride * v);
        MeshSkinVertex& vertex = vertices[v];
        float sum = 0.0F;
        for (std::size_t k = 0; k < 4; ++k) {
            const float weight = read_component(weight_data, weights.componentType, k);
            if (!std::isfinite(weight) || weight < 0.0F) {
                fail(ImportErrorKind::InvalidAttribute, path,
                     "vertex " + std::to_string(v) + " has a negative or non-finite weight");
            }
            if (weight == 0.0F) {
                continue; // its joint number means nothing
            }
            const std::uint32_t joint = joint_size == 1
                                            ? joint_data[k]
                                            : load_unaligned<std::uint16_t>(joint_data + (k * 2));
            if (joint >= skin.joint_of.size()) {
                fail(ImportErrorKind::IndexOutOfRange, path,
                     "vertex " + std::to_string(v) + " uses joint " + std::to_string(joint) +
                         " of a skin with " + std::to_string(skin.joint_of.size()));
            }
            vertex.joints[k] = skin.joint_of[joint];
            vertex.weights[k] = weight;
            sum += weight;
        }
        if (!(sum > 0.0F) || !std::isfinite(sum)) {
            fail(ImportErrorKind::InvalidAttribute, path,
                 "vertex " + std::to_string(v) + " follows no joint: its weights sum to 0");
        }
        for (float& weight : vertex.weights) {
            weight /= sum;
        }
    }
    return vertices;
}

namespace {

struct ClipReader {
    const std::filesystem::path& path;
    const tinygltf::Model& model;
    const tinygltf::Animation& source;
    const std::string& name;

    [[noreturn]] void broken(const std::string& detail) const {
        fail(ImportErrorKind::Malformed, path, "animation '" + name + "' " + detail);
    }

    [[nodiscard]] std::vector<float> times(int index) const {
        const tinygltf::Accessor& accessor = get_accessor(path, model, index, "animation input");
        if (accessor.type != TINYGLTF_TYPE_SCALAR ||
            accessor.componentType != TINYGLTF_COMPONENT_TYPE_FLOAT) {
            broken("has times that are not a float SCALAR accessor");
        }
        const AccessorSpan span = accessor_span(path, model, index, 4, "animation input");
        if (span.count == 0) {
            broken("has a channel without keys");
        }
        std::vector<float> values(span.count);
        for (std::size_t i = 0; i < span.count; ++i) {
            values[i] = load_unaligned<float>(span.data + (span.stride * i));
            if (!std::isfinite(values[i]) || values[i] < 0.0F ||
                (i > 0 && values[i] <= values[i - 1])) {
                broken("has times that are negative, not finite or not ascending");
            }
        }
        return values;
    }

    // The keys of one channel, N floats per value.
    template <std::size_t N>
    [[nodiscard]] std::vector<std::array<float, N>> values(int index, std::size_t expected) const {
        const tinygltf::Accessor& accessor = get_accessor(path, model, index, "animation output");
        const bool is_float = accessor.componentType == TINYGLTF_COMPONENT_TYPE_FLOAT;
        // Only rotations may be stored as integers.
        const bool is_packed = N == 4 && accessor.normalized &&
                               (accessor.componentType == TINYGLTF_COMPONENT_TYPE_BYTE ||
                                accessor.componentType == TINYGLTF_COMPONENT_TYPE_UNSIGNED_BYTE ||
                                accessor.componentType == TINYGLTF_COMPONENT_TYPE_SHORT ||
                                accessor.componentType == TINYGLTF_COMPONENT_TYPE_UNSIGNED_SHORT);
        if (accessor.type != (N == 4 ? TINYGLTF_TYPE_VEC4 : TINYGLTF_TYPE_VEC3) ||
            !(is_float || is_packed)) {
            broken("has values of an unsupported type");
        }
        const AccessorSpan span = accessor_span(
            path, model, index, component_size(accessor.componentType) * N, "animation output");
        if (span.count != expected) {
            broken("has " + std::to_string(span.count) + " values where its keys need " +
                   std::to_string(expected));
        }
        std::vector<std::array<float, N>> out(span.count);
        for (std::size_t i = 0; i < span.count; ++i) {
            for (std::size_t c = 0; c < N; ++c) {
                out[i][c] =
                    read_component(span.data + (span.stride * i), accessor.componentType, c);
                if (!std::isfinite(out[i][c])) {
                    broken("has a value that is not finite");
                }
            }
        }
        return out;
    }

    template <typename T>
    [[nodiscard]] animation::Track<T> track(const tinygltf::AnimationChannel& channel,
                                            std::uint32_t joint) const {
        if (channel.sampler < 0 ||
            static_cast<std::size_t>(channel.sampler) >= source.samplers.size()) {
            broken("references a sampler that does not exist");
        }
        const tinygltf::AnimationSampler& sampler =
            source.samplers[static_cast<std::size_t>(channel.sampler)];
        animation::Track<T> track;
        track.joint = joint;
        if (sampler.interpolation == "STEP") {
            track.interpolation = animation::Interpolation::Step;
        } else if (sampler.interpolation == "CUBICSPLINE") {
            track.interpolation = animation::Interpolation::CubicSpline;
        } else if (sampler.interpolation != "LINEAR") {
            broken("has the unknown interpolation '" + sampler.interpolation + "'");
        }
        track.times = times(sampler.input);
        const bool cubic = track.interpolation == animation::Interpolation::CubicSpline;
        const std::size_t expected = track.times.size() * (cubic ? 3 : 1);
        track.values.reserve(expected);
        if constexpr (std::is_same_v<T, glm::quat>) {
            for (const auto& v : values<4>(sampler.output, expected)) {
                glm::quat rotation(v[3], v[0], v[1], v[2]);
                if (!cubic || track.values.size() % 3 == 1) {
                    const float length = glm::length(rotation);
                    if (!(length > 0.0F)) {
                        broken("has a rotation of length 0");
                    }
                    rotation = rotation / length;
                }
                track.values.push_back(rotation);
            }
        } else {
            for (const auto& v : values<3>(sampler.output, expected)) {
                track.values.emplace_back(v[0], v[1], v[2]);
            }
        }
        return track;
    }
};

// A name no clip has yet: scenes refer to clips by name.
std::string unique_name(const std::string& wanted, const std::set<std::string>& taken) {
    std::string name = wanted;
    for (std::size_t n = 2; taken.contains(name); ++n) {
        name = wanted + " (" + std::to_string(n) + ")";
    }
    return name;
}

} // namespace

std::vector<animation::Clip> read_clips(const std::filesystem::path& path,
                                        const tinygltf::Model& model, const Skin& skin,
                                        const SkinNodes& nodes,
                                        const std::function<void(std::string)>& warn) {
    std::vector<animation::Clip> clips;
    std::set<std::string> names;
    for (std::size_t a = 0; a < model.animations.size(); ++a) {
        const tinygltf::Animation& source = model.animations[a];
        const std::string wanted = source.name.empty() ? "Clip " + std::to_string(a) : source.name;
        animation::Clip clip;
        clip.name = unique_name(wanted, names);
        const ClipReader reader{.path = path, .model = model, .source = source, .name = clip.name};
        std::size_t ignored = 0;
        std::set<std::pair<std::uint32_t, std::string_view>> moved;
        const auto add = [&clip](auto& tracks, auto track) {
            clip.duration = std::max(clip.duration, track.times.back());
            tracks.push_back(std::move(track));
        };
        for (const tinygltf::AnimationChannel& channel : source.channels) {
            if (channel.target_node >= 0 &&
                static_cast<std::size_t>(channel.target_node) >= model.nodes.size()) {
                reader.broken("moves a node that does not exist");
            }
            const std::int32_t output =
                channel.target_node < 0
                    ? -1
                    : nodes.output_of[static_cast<std::size_t>(channel.target_node)];
            const std::int32_t joint =
                output < 0 ? -1 : skin.joint_of_node[static_cast<std::size_t>(output)];
            const std::string& property = channel.target_path;
            if (joint < 0 ||
                (property != "translation" && property != "rotation" && property != "scale")) {
                ++ignored;
                continue;
            }
            const auto number = static_cast<std::uint32_t>(joint);
            if (!moved.emplace(number, property).second) {
                reader.broken("moves the " + property + " of a joint twice");
            }
            if (property == "translation") {
                add(clip.translations, reader.track<core::Vec3>(channel, number));
            } else if (property == "rotation") {
                add(clip.rotations, reader.track<glm::quat>(channel, number));
            } else {
                add(clip.scales, reader.track<core::Vec3>(channel, number));
            }
        }
        if (ignored > 0) {
            warn("animation '" + clip.name + "': " + std::to_string(ignored) +
                 " channel(s) ignored; they do not move a joint");
        }
        if (moved.empty()) {
            warn("animation '" + clip.name + "' moves no joint and was left out");
            continue;
        }
        if (clip.name != wanted) {
            warn("two animations are named '" + wanted + "'; the later one is '" + clip.name + "'");
        }
        names.insert(clip.name);
        clips.push_back(std::move(clip));
    }
    return clips;
}

} // namespace aurore::assets::gltf
