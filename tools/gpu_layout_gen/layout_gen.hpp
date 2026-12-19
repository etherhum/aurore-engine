#pragma once

// The GPU layout generator (ADR-0043 Decision 3, 0044:T004): turns a Slang layout module
// (shaders/layouts/<module>.slang) into the C++ header aurore/gpu_layouts/<module>.hpp. The
// module's text only names the declarations; every offset, size, array stride and constant value
// comes from slangc, through the reflection of a probe shader this library writes.
//
// The build runs, per module: `probe` (write_probe), slangc -reflection-json, `emit` (emit_header).

#include <nlohmann/json_fwd.hpp>
#include <string>
#include <string_view>
#include <vector>

namespace aurore::gpu_layout_gen {

// The declarations of a layout module, in source order.
struct LayoutModule {
    std::string name; // the file's stem; the generated header has the same one
    std::vector<std::string> constants;
    std::vector<std::string> structs;
};

// Reads the declarations of a module. A layout module holds only imports, structs and
// `static const uint` constants, so that everything in it reaches C++; anything else throws
// std::runtime_error naming the statement.
[[nodiscard]] LayoutModule parse_module(std::string_view name, std::string_view source);

// A compute shader whose reflection describes every declaration of `module`.
[[nodiscard]] std::string write_probe(const LayoutModule& module);

// The C++ header for `module` from its probe's reflection. Throws std::runtime_error when a layout
// has no exact C++ equivalent (an unsupported type, a padded array element, a nested struct that is
// not declared earlier in the module).
[[nodiscard]] std::string emit_header(const LayoutModule& module, const nlohmann::json& reflection);

} // namespace aurore::gpu_layout_gen
