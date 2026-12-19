// aurore_gpu_layout_gen probe <module.slang> <probe.slang>
// aurore_gpu_layout_gen emit <module.slang> <reflection.json> <header.hpp>
//
// The two steps around slangc of one layout module (layout_gen.hpp); run by
// engine/gpu_layouts/CMakeLists.txt.

#include <cstddef>
#include <cstdio>
#include <exception>
#include <fstream>
#include <iterator>
#include <nlohmann/json.hpp>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

#include "layout_gen.hpp"

namespace {

using aurore::gpu_layout_gen::LayoutModule;

[[nodiscard]] std::optional<std::string> try_read(const char* path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        return std::nullopt;
    }
    return std::string(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
}

[[nodiscard]] std::string read_file(const char* path) {
    std::optional<std::string> text = try_read(path);
    if (!text) {
        throw std::runtime_error(std::string("cannot read ") + path);
    }
    return *std::move(text);
}

// Leaves an unchanged file alone, so its includers are not rebuilt.
void write_file(const char* path, const std::string& text) {
    if (try_read(path) == text) {
        return;
    }
    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    file << text;
    file.close();
    if (!file) {
        throw std::runtime_error(std::string("cannot write ") + path);
    }
}

// The module's name is its file's stem.
[[nodiscard]] LayoutModule read_module(const char* path) {
    std::string_view name = path;
    name.remove_prefix(name.find_last_of("/\\") + 1); // npos + 1 == 0: no directory
    name = name.substr(0, name.find('.'));
    return aurore::gpu_layout_gen::parse_module(name, read_file(path));
}

int run(std::span<char*> args) {
    const std::string_view command = args.size() > 1 ? args[1] : "";
    if (command == "probe" && args.size() == 4) {
        write_file(args[3], aurore::gpu_layout_gen::write_probe(read_module(args[2])));
        return 0;
    }
    if (command == "emit" && args.size() == 5) {
        write_file(args[4], aurore::gpu_layout_gen::emit_header(
                                read_module(args[2]), nlohmann::json::parse(read_file(args[3]))));
        return 0;
    }
    std::fputs("usage: aurore_gpu_layout_gen probe <module.slang> <probe.slang>\n"
               "       aurore_gpu_layout_gen emit <module.slang> <reflection.json> <header.hpp>\n",
               stderr);
    return 2;
}

} // namespace

int main(int argc, char** argv) {
    try {
        return run({argv, static_cast<std::size_t>(argc)});
    } catch (const std::exception& error) {
        std::fprintf(stderr, "aurore_gpu_layout_gen: error: %s\n", error.what());
        return 1;
    }
}
