#include <aurore/shader_system/reflection.hpp>

#include <nlohmann/json.hpp>
#include <optional>
#include <stdexcept>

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

    if (binding_kind == "pushConstantBuffer") {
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

void collect_parameters(const Json& array, std::vector<ShaderParameter>& out) {
    for (const Json& param : array) {
        if (auto parsed = parse_parameter(param)) {
            out.push_back(std::move(*parsed));
        }
    }
}

// Windows clang-cl ASan can misrecover message-temporary storage in a catch
// cleanup funclet (0016:T004b native debugger evidence). Keep error formatting
// in an ordinary, fully instrumented frame; parsing/type/message stay unchanged.
// Revisit on LLVM/runtime upgrades using the original malformed-JSON test.
#if defined(_WIN32) && defined(__clang__)
#if __has_feature(address_sanitizer)
[[clang::noinline]]
#endif
#endif
[[noreturn]] void throw_reflection_parse_error(const Json::parse_error& error) {
    throw std::runtime_error(
        std::string("aurore::shader_system: failed to parse reflection JSON: ") + error.what());
}

} // namespace

ReflectionData parse_reflection_json(std::string_view json_text) {
    Json root;
    try {
        root = Json::parse(json_text);
    } catch (const Json::parse_error& e) {
        throw_reflection_parse_error(e);
    }

    ReflectionData result;

    if (root.contains("parameters")) {
        collect_parameters(root.at("parameters"), result.parameters);
    }

    if (root.contains("entryPoints")) {
        for (const Json& entry_point : root.at("entryPoints")) {
            if (entry_point.contains("parameters")) {
                collect_parameters(entry_point.at("parameters"), result.parameters);
            }
        }
    }

    return result;
}

} // namespace aurore::shader_system
