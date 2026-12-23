#include <aurore/shader_system/reflection.hpp>

#include <algorithm>
#include <cstdint>
#include <nlohmann/json.hpp>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>

namespace aurore::shader_system {

namespace {

using Json = nlohmann::json;

// Classifies a "resource" typed parameter (type.kind == "resource") into
// the engine's ResourceKind, based on slangc's `combined`/`baseShape`/
// `access` fields. Only the shapes Aurore's shaders actually use are
// distinguished precisely; anything else falls back to a reasonable
// default rather than being dropped, since it is still a real GPU
// resource binding.
ResourceKind classify_resource_type(const Json& type) {
    const bool combined = type.value("combined", false);
    const std::string base_shape = type.value("baseShape", "");
    const std::string access = type.value("access", "");

    if (combined) {
        return ResourceKind::CombinedImageSampler;
    }
    if (base_shape == "sampler") {
        return ResourceKind::Sampler;
    }
    if (base_shape.find("structuredBuffer") != std::string::npos ||
        base_shape.find("byteAddressBuffer") != std::string::npos) {
        return ResourceKind::StorageBuffer;
    }
    if (access == "readWrite" || access == "write") {
        return ResourceKind::StorageImage;
    }
    return ResourceKind::SampledImage;
}

// Whether `param` is a push-constant block. SPIR-V says so. Metal has no push constants: slangc
// writes the block as an ordinary constant buffer. The shaders declare no other one, since every
// other parameter belongs to a parameter block.
bool is_push_constants(const Json& param) {
    const std::string binding = param.value("binding", Json::object()).value("kind", "");
    return binding == "pushConstantBuffer" ||
           (binding == "constantBuffer" &&
            param.value("type", Json::object()).value("kind", "") == "constantBuffer");
}

// The buffer slot of a push-constant block in Metal. The index SPIR-V gives counts blocks: it is
// not a slot.
void parse_push_constant_slot(const Json& param, rhi::ShaderBindings& out) {
    if (!is_push_constants(param) || param.at("binding").at("kind") != "constantBuffer") {
        return;
    }
    if (out.push_constant_slot) {
        throw std::runtime_error("aurore::shader_system: '" + param.value("name", "") +
                                 "' is a second constant buffer outside a parameter block");
    }
    out.push_constant_slot = param.at("binding").value("index", 0U);
}

// Attempts to turn one raw reflection JSON parameter object into a
// ShaderParameter. Returns std::nullopt for parameters this parser
// deliberately does not track (varying inputs/outputs, Slang's
// "ordinary" per-entry-point uniforms — see reflection.hpp).
std::optional<ShaderParameter> parse_parameter(const Json& param) {
    if (!param.contains("binding")) {
        return std::nullopt;
    }
    const Json& binding = param.at("binding");
    const std::string binding_kind = binding.value("kind", "");
    const std::string name = param.value("name", "");

    if (binding_kind == "descriptorTableSlot") {
        if (!param.contains("type")) {
            return std::nullopt;
        }
        const Json& type = param.at("type");
        std::string type_kind = type.value("kind", "");

        // Bindless/unbounded resource arrays (e.g. Aurore's M3 bindless
        // texture array: `Sampler2D textures[]`) reflect as an "array"
        // wrapping the actual resource type, rather than a "resource"
        // directly. Unwrap one level so classification below sees the
        // real resource - the array-ness itself (bounded/unbounded
        // count) does not change how Aurore's RHI needs to bind it (one
        // descriptor set slot, indexed dynamically).
        const Json* effective_type = &type;
        if (type_kind == "array" && type.contains("elementType")) {
            effective_type = &type.at("elementType");
            type_kind = effective_type->value("kind", "");
        }

        ResourceKind kind = ResourceKind::Unknown;
        if (type_kind == "resource") {
            kind = classify_resource_type(*effective_type);
        } else if (type_kind == "constantBuffer") {
            kind = ResourceKind::UniformBuffer;
        } else {
            return std::nullopt;
        }

        ShaderParameter out;
        out.name = name;
        out.kind = kind;
        out.set = binding.value("space", 0u);
        out.binding = binding.value("index", 0u);
        return out;
    }

    if (is_push_constants(param)) {
        ShaderParameter out;
        out.name = name;
        out.kind = ResourceKind::PushConstant;
        out.push_constant_offset = 0;
        out.push_constant_size = 0;

        // Push constant size comes from the constant buffer's element
        // layout (the struct's total size), not the outer "binding"
        // object (which only carries the push-constant-block index).
        if (param.contains("type")) {
            const Json& type = param.at("type");
            if (type.contains("elementVarLayout")) {
                const Json& element_layout = type.at("elementVarLayout");
                if (element_layout.contains("binding")) {
                    const Json& element_binding = element_layout.at("binding");
                    out.push_constant_offset = element_binding.value("offset", 0u);
                    out.push_constant_size = element_binding.value("size", 0u);
                }
            }
        }
        return out;
    }

    // "uniform" (Slang's ordinary/legacy per-entry-point uniform, not
    // used by Aurore's shaders), "varyingInput", "varyingOutput" (vertex
    // attributes / fragment outputs, not descriptor resources): none of
    // these are tracked by ReflectionData.
    return std::nullopt;
}

// The slot of a block's field: its binding on Vulkan. On Metal a block is an argument buffer whose
// textures, samplers and buffers are 8-byte handles, given by offset: the same numbers then.
std::optional<std::uint32_t> field_slot(const Json& field) {
    constexpr std::uint32_t kMetalHandleSize = 8;
    const Json binding = field.value("binding", Json::object());
    const std::string kind = binding.value("kind", "");
    if (kind == "descriptorTableSlot") {
        return binding.value("index", 0U);
    }
    if (kind == "uniform") {
        return binding.value("offset", 0U) / kMetalHandleSize;
    }
    return std::nullopt;
}

// The set of a block on Vulkan, the index of its argument buffer on Metal. A block holding an
// unbounded array has several bindings there, the buffer first.
std::uint32_t block_set(const Json& param) {
    const Json binding = param.contains("bindings") ? param.at("bindings").at(0)
                                                    : param.value("binding", Json::object());
    return binding.value("index", 0U);
}

[[noreturn]] void refuse_field(const std::string& block, const std::string& field,
                               const char* problem) {
    throw std::runtime_error("aurore::shader_system: parameter block field '" + block + "." +
                             field + "' " + problem);
}

rhi::TextureShape texture_shape(const std::string& block, const std::string& field,
                                const Json& type) {
    const std::string base_shape = type.value("baseShape", "");
    const bool array = type.value("array", false);
    if (base_shape == "texture2D") {
        return array ? rhi::TextureShape::Texture2DArray : rhi::TextureShape::Texture2D;
    }
    if (base_shape == "textureCube" && !array) {
        return rhi::TextureShape::TextureCube;
    }
    if (base_shape == "texture3D" && !array) {
        return rhi::TextureShape::Texture3D;
    }
    refuse_field(block, field, "has a resource shape the RHI does not bind");
}

// One field of a block: a separate texture, a sampler or a buffer.
rhi::BindGroupLayoutEntry parse_block_field(const std::string& block, const Json& field) {
    rhi::BindGroupLayoutEntry entry;
    entry.name = field.value("name", "");
    const Json& type = field.at("type");
    const std::string type_kind = type.value("kind", "");
    const std::optional<std::uint32_t> slot = field_slot(field);
    if (!slot) {
        refuse_field(block, entry.name, "is not a texture, a sampler or a buffer");
    }
    entry.binding = *slot;
    if (type_kind == "samplerState") {
        entry.kind = rhi::BindingKind::Sampler;
        return entry;
    }
    if (type_kind != "resource") {
        refuse_field(block, entry.name, "is not a texture, a sampler or a buffer");
    }
    switch (classify_resource_type(type)) {
    case ResourceKind::StorageBuffer:
        entry.kind = type.value("access", "").empty() ? rhi::BindingKind::ReadOnlyBuffer
                                                      : rhi::BindingKind::StorageBuffer;
        return entry;
    case ResourceKind::StorageImage:
        entry.kind = rhi::BindingKind::StorageTexture;
        entry.shape = texture_shape(block, entry.name, type);
        if (entry.shape == rhi::TextureShape::TextureCube) {
            refuse_field(block, entry.name, "writes a cube: declare a RWTexture2DArray");
        }
        return entry;
    case ResourceKind::SampledImage:
        entry.kind = rhi::BindingKind::SampledTexture;
        entry.shape = texture_shape(block, entry.name, type);
        return entry;
    default:
        refuse_field(block, entry.name, "combines a texture and a sampler: declare them apart");
    }
}

// Whether `fields` are those of the bindless table (shaders/bindless.slang): an unbounded array of
// textures makes a block the table, and the RHI owns its layout, so it must match exactly. In Metal
// the array has the size that stands for "unbounded" there.
bool is_bindless_table(const std::string& block, const Json& fields) {
    const auto unbounded = [](const Json& field) {
        const Json& type = field.at("type");
        return type.value("kind", "") == "array" &&
               (type.value("elementCount", 1U) == 0U ||
                type.value("elementCount", 1U) == rhi::kMetalBindlessTextures);
    };
    if (std::ranges::none_of(fields, unbounded)) {
        return false;
    }
    const bool matches =
        fields.size() == 2 && fields[0].at("type").value("kind", "") == "samplerState" &&
        field_slot(fields[0]) == rhi::kBindlessSamplerBinding && unbounded(fields[1]) &&
        field_slot(fields[1]) == rhi::kBindlessTextureBinding;
    if (!matches || classify_resource_type(fields[1].at("type").at("elementType")) !=
                        ResourceKind::SampledImage) {
        refuse_field(block, fields.back().value("name", ""),
                     "is unbounded outside the bindless table's layout (bindless.slang)");
    }
    return true;
}

bool parse_block(const Json& param, rhi::ShaderBindings& out) {
    if (!param.contains("type") || param.at("type").value("kind", "") != "parameterBlock") {
        return false;
    }
    const std::string name = param.value("name", "");
    const std::uint32_t set = block_set(param);
    const Json& fields = param.at("type").at("elementType").at("fields");
    if (is_bindless_table(name, fields)) {
        out.bindless_set = set;
        return true;
    }
    rhi::BindGroupLayout layout{.name = name, .set = set, .entries = {}};
    for (const Json& field : fields) {
        layout.entries.push_back(parse_block_field(name, field));
    }
    out.groups.push_back(std::move(layout));
    return true;
}

void collect_parameters(const Json& array, ReflectionData& out) {
    for (const Json& param : array) {
        if (parse_block(param, out.bindings)) {
            continue;
        }
        parse_push_constant_slot(param, out.bindings);
        if (auto parsed = parse_parameter(param)) {
            out.parameters.push_back(std::move(*parsed));
        }
    }
}

} // namespace

ReflectionData parse_reflection_json(std::string_view json_text) {
    // The exception leaves after the handler: thrown inside it, it aborts the process under
    // Windows clang-cl ASan (TD-0005).
    Json root;
    std::string parse_failure;
    try {
        root = Json::parse(json_text);
    } catch (const Json::parse_error& e) {
        parse_failure = e.what();
    }
    if (!parse_failure.empty()) {
        throw std::runtime_error("aurore::shader_system: failed to parse reflection JSON: " +
                                 parse_failure);
    }

    ReflectionData result;

    if (root.contains("parameters")) {
        collect_parameters(root.at("parameters"), result);
    }

    if (root.contains("entryPoints")) {
        for (const Json& entry_point : root.at("entryPoints")) {
            if (entry_point.contains("parameters")) {
                collect_parameters(entry_point.at("parameters"), result);
            }
            if (entry_point.contains("threadGroupSize")) {
                entry_point.at("threadGroupSize").get_to(result.bindings.thread_group_size);
            }
        }
    }

    return result;
}

} // namespace aurore::shader_system
