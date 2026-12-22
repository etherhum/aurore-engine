#include <aurore/core/utf8.hpp>
#include <aurore/shader_system/shader_library.hpp>

#include <algorithm>
#include <cstddef>
#include <fstream>
#include <ios>
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <utility>

namespace aurore::shader_system {

namespace {

using Json = nlohmann::json;

constexpr const char* kManifestFile = "manifest.json";
constexpr int kManifestVersion = 1;

[[noreturn]] void fail(const std::string& message) {
    throw std::runtime_error("aurore::shader_system: " + message);
}

std::vector<std::uint8_t> read_file(const std::filesystem::path& path) {
    std::ifstream stream(path, std::ios::binary | std::ios::ate);
    if (!stream.is_open()) {
        fail("failed to open " + core::to_utf8(path));
    }
    const std::streamoff size = stream.tellg();
    if (size <= 0) {
        fail("empty or unreadable file " + core::to_utf8(path));
    }
    std::vector<std::uint8_t> bytes(static_cast<std::size_t>(size));
    stream.seekg(0);
    if (!stream.read(reinterpret_cast<char*>(bytes.data()), size)) {
        fail("failed to read " + core::to_utf8(path));
    }
    return bytes;
}

// "name" or "name[A=0,B=1]", the keys sorted: the map key and the name in error messages.
std::string variant_key(std::string_view name, ShaderDefines defines) {
    std::ranges::sort(defines);
    std::string key(name);
    if (!defines.empty()) {
        key += '[' + PermutationCombination{.defines = std::move(defines)}.suffix() + ']';
    }
    return key;
}

rhi::ShaderStage parse_stage(const std::string& stage) {
    if (stage == "vertex") {
        return rhi::ShaderStage::Vertex;
    }
    if (stage == "fragment") {
        return rhi::ShaderStage::Fragment;
    }
    if (stage == "compute") {
        return rhi::ShaderStage::Compute;
    }
    fail("unknown shader stage '" + stage + "'");
}

} // namespace

ShaderLibrary::ShaderLibrary(const std::filesystem::path& directory, rhi::ShaderFormat format)
    : format_(format) {
    if (format == rhi::ShaderFormat::Unknown) {
        throw std::invalid_argument("aurore::shader_system: ShaderLibrary needs a shader format");
    }
    const std::filesystem::path manifest_path = directory / kManifestFile;
    const std::vector<std::uint8_t> text = read_file(manifest_path);
    const std::string format_name(rhi::shader_format_name(format));
    std::string error;
    try {
        const Json manifest = Json::parse(text);
        if (manifest.at("version").get<int>() != kManifestVersion) {
            fail("unsupported version");
        }
        for (const Json& shader : manifest.at("shaders")) {
            ShaderDefines defines;
            for (const auto& [key, value] : shader.at("defines").items()) {
                defines.emplace_back(key, value.get<std::string>());
            }
            Variant variant;
            variant.stage = parse_stage(shader.at("stage").get<std::string>());
            variant.entry = shader.at("entry").get<std::string>();
            const Json& formats = shader.at("formats");
            if (formats.contains(format_name)) {
                const Json& files = formats.at(format_name);
                // Only for a format whose code names the function otherwise.
                variant.entry = files.value("entry", variant.entry);
                variant.code_path =
                    directory / core::path_from_utf8(files.at("code").get<std::string>());
                variant.reflection_path =
                    directory / core::path_from_utf8(files.at("reflection").get<std::string>());
            }
            std::string key = variant_key(shader.at("name").get<std::string>(), std::move(defines));
            if (!variants_.emplace(key, std::move(variant)).second) {
                fail("duplicate shader " + key);
            }
        }
    } catch (const std::exception& cause) {
        error = cause.what();
    }
    if (!error.empty()) {
        fail("malformed shader manifest " + core::to_utf8(manifest_path) + ": " + error);
    }
}

ShaderLibrary::Variant& ShaderLibrary::find(std::string_view name, const ShaderDefines& defines) {
    const std::string key = variant_key(name, defines);
    const auto it = variants_.find(key);
    if (it == variants_.end()) {
        fail("the shader manifest has no " + key);
    }
    if (it->second.code_path.empty()) {
        fail("shader " + key + " was not built for " + std::string(shader_format_name(format_)));
    }
    return it->second;
}

rhi::ShaderModuleDesc ShaderLibrary::load(std::string_view name, const ShaderDefines& defines) {
    Variant& variant = find(name, defines);
    if (variant.bytes.empty()) {
        variant.bytes = read_file(variant.code_path);
    }
    rhi::ShaderModuleDesc shader{
        .stage = variant.stage,
        .code = {.format = format_, .bytes = variant.bytes, .entry = variant.entry},
        .bindings = reflection(name, defines).bindings};
    if (const char* error = rhi::shader_module_error(shader, variant.stage, format_)) {
        fail(core::to_utf8(variant.code_path) + ": " + error);
    }
    return shader;
}

const ReflectionData& ShaderLibrary::reflection(std::string_view name,
                                                const ShaderDefines& defines) {
    Variant& variant = find(name, defines);
    if (!variant.reflection) {
        const std::vector<std::uint8_t> text = read_file(variant.reflection_path);
        variant.reflection = parse_reflection_json(
            std::string_view(reinterpret_cast<const char*>(text.data()), text.size()));
    }
    return *variant.reflection;
}

} // namespace aurore::shader_system
