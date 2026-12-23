#include "layout_gen.hpp"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <format>
#include <map>
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <utility>

namespace aurore::gpu_layout_gen {

namespace {

constexpr std::uint32_t kWordBytes = 4; // every supported scalar
constexpr std::uint32_t kHalfWordBits = 16;

[[nodiscard]] bool is_space(char c) noexcept {
    return std::isspace(static_cast<unsigned char>(c)) != 0;
}

[[nodiscard]] bool is_identifier(char c) noexcept {
    return std::isalnum(static_cast<unsigned char>(c)) != 0 || c == '_';
}

[[nodiscard]] std::string without_comments(std::string_view source) {
    std::string result;
    result.reserve(source.size());
    for (std::size_t i = 0; i < source.size();) {
        if (source.substr(i, 2) == "//") {
            i = std::min(source.find('\n', i), source.size());
        } else if (source.substr(i, 2) == "/*") {
            const std::size_t end = source.find("*/", i + 2);
            i = end == std::string_view::npos ? source.size() : end + 2;
            result += ' ';
        } else {
            result += source[i++];
        }
    }
    return result;
}

[[nodiscard]] std::vector<std::string> words_of(std::string_view statement) {
    std::vector<std::string> words;
    for (std::size_t i = 0; i < statement.size();) {
        if (is_space(statement[i])) {
            ++i;
            continue;
        }
        std::size_t end = i + 1;
        if (is_identifier(statement[i])) {
            while (end < statement.size() && is_identifier(statement[end])) {
                ++end;
            }
        }
        words.emplace_back(statement.substr(i, end - i));
        i = end;
    }
    return words;
}

// The module's top-level statements: each ends at a `;` outside every brace.
[[nodiscard]] std::vector<std::string> statements_of(std::string_view name, std::string_view text) {
    std::vector<std::string> statements;
    std::string current;
    int depth = 0;
    for (const char c : text) {
        if (c == '{') {
            ++depth;
        } else if (c == '}') {
            --depth;
        }
        if (c == ';' && depth == 0) {
            statements.push_back(std::move(current));
            current.clear();
        } else {
            current += c;
        }
    }
    if (depth != 0 || !std::ranges::all_of(current, is_space)) {
        throw std::runtime_error(
            std::format("layout module '{}': unterminated declaration at its end", name));
    }
    return statements;
}

// A field's C++ form: `type name[dims...]`, `bytes` long.
struct CppType {
    std::string type;
    std::string dimensions;
    std::uint32_t bytes = 0;
};

using StructSizes = std::map<std::string, std::uint32_t, std::less<>>;

[[nodiscard]] CppType scalar_type(const nlohmann::json& type, const std::string& where) {
    const std::string scalar = type.at("scalarType").get<std::string>();
    if (scalar == "float32") {
        return {.type = "float", .dimensions = {}, .bytes = kWordBytes};
    }
    if (scalar == "uint32") {
        return {.type = "std::uint32_t", .dimensions = {}, .bytes = kWordBytes};
    }
    if (scalar == "int32") {
        return {.type = "std::int32_t", .dimensions = {}, .bytes = kWordBytes};
    }
    throw std::runtime_error(std::format("{}: unsupported scalar type '{}'", where, scalar));
}

[[nodiscard]] CppType cpp_type(const nlohmann::json& type, const StructSizes& structs,
                               const std::string& where) {
    const std::string kind = type.at("kind").get<std::string>();
    if (kind == "scalar") {
        return scalar_type(type, where);
    }
    if (kind == "vector" || kind == "matrix") {
        CppType result = scalar_type(type.at("elementType"), where);
        const auto count = kind == "vector" ? type.at("elementCount").get<std::uint32_t>()
                                            : type.at("rowCount").get<std::uint32_t>() *
                                                  type.at("columnCount").get<std::uint32_t>();
        result.dimensions = std::format("[{}]", count);
        result.bytes *= count;
        return result;
    }
    if (kind == "array") {
        CppType result = cpp_type(type.at("elementType"), structs, where);
        const auto count = type.at("elementCount").get<std::uint32_t>();
        const auto stride = type.at("uniformStride").get<std::uint32_t>();
        if (count == 0 || stride != result.bytes) {
            throw std::runtime_error(
                std::format("{}: array of {} elements with a stride of {} B for a {} B element; "
                            "use elements that fill their stride",
                            where, count, stride, result.bytes));
        }
        result.dimensions = std::format("[{}]{}", count, result.dimensions);
        result.bytes *= count;
        return result;
    }
    if (kind == "struct") {
        const std::string name = type.at("name").get<std::string>();
        if (name == "PackedFloat3") { // layouts/packed.slang
            return {.type = "float", .dimensions = "[3]", .bytes = 3 * kWordBytes};
        }
        const auto known = structs.find(name);
        if (known == structs.end()) {
            throw std::runtime_error(std::format(
                "{}: struct '{}' must be declared earlier in the same module", where, name));
        }
        return {.type = name, .dimensions = {}, .bytes = known->second};
    }
    throw std::runtime_error(std::format("{}: unsupported type kind '{}'", where, kind));
}

// The text of the field's [CppDefault("...")] attribute (layouts/attributes.slang), or "".
[[nodiscard]] std::string default_of(const nlohmann::json& field) {
    const auto attributes = field.find("userAttribs");
    if (attributes == field.end()) {
        return {};
    }
    for (const nlohmann::json& attribute : *attributes) {
        if (attribute.at("name") == "CppDefault") {
            return attribute.at("arguments").at(0).get<std::string>();
        }
    }
    return {};
}

[[nodiscard]] const nlohmann::json& probe_struct(const nlohmann::json& reflection,
                                                 const std::string& parameter) {
    for (const nlohmann::json& candidate : reflection.at("parameters")) {
        if (candidate.at("name") == parameter) {
            return candidate.at("type").at("resultType");
        }
    }
    throw std::runtime_error(std::format("the probe's reflection has no '{}'", parameter));
}

[[nodiscard]] std::uint32_t constant_value(const nlohmann::json& reflection,
                                           const std::string& name) {
    const nlohmann::json& arguments =
        probe_struct(reflection, "constant_" + name).at("userAttribs").at(0).at("arguments");
    return (arguments.at(0).get<std::uint32_t>() << kHalfWordBits) |
           arguments.at(1).get<std::uint32_t>();
}

// Appends the struct `name` and its static_asserts; returns its size (the stride of an array of it,
// so a C++ array matches a structured buffer).
std::uint32_t emit_struct(std::string& out, const nlohmann::json& reflection,
                          const std::string& name, const StructSizes& structs) {
    const nlohmann::json& records =
        probe_struct(reflection, "layout_" + name).at("fields").at(0).at("type");
    const auto size = records.at("uniformStride").get<std::uint32_t>();

    std::string members;
    std::string checks;
    std::uint32_t end = 0;
    std::uint32_t gaps = 0;
    const auto fill_gap_to = [&](std::uint32_t offset, const std::string& where) {
        if (offset < end || (offset - end) % kWordBytes != 0) {
            throw std::runtime_error(
                std::format("{}: offset {} after a field ending at {}", where, offset, end));
        }
        if (offset > end) {
            members += std::format("    std::uint32_t _gap{}[{}] = {{}};\n", gaps++,
                                   (offset - end) / kWordBytes);
        }
        end = offset;
    };
    for (const nlohmann::json& field : records.at("elementType").at("fields")) {
        const std::string field_name = field.at("name").get<std::string>();
        const std::string where = std::format("{}::{}", name, field_name);
        const auto offset = field.at("binding").at("offset").get<std::uint32_t>();
        const CppType type = cpp_type(field.at("type"), structs, where);
        if (type.bytes != field.at("binding").at("size").get<std::uint32_t>()) {
            throw std::runtime_error(std::format("{}: {} B in C++ but {} B in the shader", where,
                                                 type.bytes,
                                                 field.at("binding").at("size").dump()));
        }
        fill_gap_to(offset, where);
        const std::string value = default_of(field);
        const bool scalar = type.dimensions.empty() && !structs.contains(type.type);
        members += std::format("    {} {}{} = {};\n", type.type, field_name, type.dimensions,
                               scalar && !value.empty() ? value : std::format("{{{}}}", value));
        checks += std::format("static_assert(offsetof({}, {}) == {});\n", name, field_name, offset);
        end = offset + type.bytes;
    }
    fill_gap_to(size, name);

    out += std::format("\nstruct {} {{\n{}}};\nstatic_assert(sizeof({}) == {});\n", name, members,
                       name, size);
    out += std::format("static_assert(std::is_trivially_copyable_v<{}>);\n{}", name, checks);
    return size;
}

} // namespace

LayoutModule parse_module(std::string_view name, std::string_view source) {
    LayoutModule module{.name = std::string(name), .constants = {}, .structs = {}};
    for (const std::string& statement : statements_of(name, without_comments(source))) {
        const std::vector<std::string> words = words_of(statement);
        if (words.empty() || words[0] == "import") {
            continue;
        }
        if (words.size() > 2 && words[0] == "struct" && words[2] == "{") {
            module.structs.push_back(words[1]);
        } else if (words.size() > 4 && words[0] == "static" && words[1] == "const" &&
                   words[2] == "uint" && words[4] == "=") {
            module.constants.push_back(words[3]);
        } else {
            std::string text;
            for (const std::string& word : words) {
                text += text.empty() ? word : " " + word;
            }
            throw std::runtime_error(std::format(
                "layout module '{}': only imports, structs and `static const uint` constants are "
                "allowed, not '{}'",
                name, text));
        }
    }
    if (module.constants.empty() && module.structs.empty()) {
        throw std::runtime_error(std::format("layout module '{}' declares nothing", name));
    }
    return module;
}

std::string write_probe(const LayoutModule& module) {
    std::string probe = std::format(
        "// Generated by aurore_gpu_layout_gen; reflection input only.\nimport layouts.{};\n\n"
        "[__AttributeUsage(_AttributeTargets.Struct)]\n"
        "struct ConstantValueAttribute {{ int high; int low; }};\n\n",
        module.name);
    for (const std::string& name : module.constants) {
        // Two halves, because an attribute argument is a signed integer.
        probe += std::format("[ConstantValue(int({0} >> 16u), int({0} & 0xFFFFu))]\n"
                             "struct Constant_{0} {{ uint unused; }};\n"
                             "StructuredBuffer<Constant_{0}> constant_{0};\n",
                             name);
    }
    for (const std::string& name : module.structs) {
        probe += std::format("struct Layout_{0} {{ {0} records[2]; }};\n"
                             "StructuredBuffer<Layout_{0}> layout_{0};\n",
                             name);
    }
    probe += "\nRWStructuredBuffer<uint> probe_output;\n"
             "[shader(\"compute\")][numthreads(1, 1, 1)] void main() { probe_output[0] = 0; }\n";
    return probe;
}

std::string emit_header(const LayoutModule& module, const nlohmann::json& reflection) {
    std::string out =
        std::format("// Generated by aurore_gpu_layout_gen from shaders/layouts/{}.slang, which "
                    "documents the\n// fields. Do not edit: change the Slang module and build.\n"
                    "#pragma once\n\n#include <cstddef>\n#include <cstdint>\n"
                    "#include <type_traits>\n\nnamespace aurore::gpu_layouts {{\n",
                    module.name);
    if (!module.constants.empty()) {
        out += '\n';
    }
    for (const std::string& name : module.constants) {
        out += std::format("inline constexpr std::uint32_t {} = {}U;\n", name,
                           constant_value(reflection, name));
    }
    StructSizes sizes;
    for (const std::string& name : module.structs) {
        const std::uint32_t size = emit_struct(out, reflection, name, sizes);
        sizes.emplace(name, size);
    }
    out += "\n} // namespace aurore::gpu_layouts\n";
    return out;
}

} // namespace aurore::gpu_layout_gen
