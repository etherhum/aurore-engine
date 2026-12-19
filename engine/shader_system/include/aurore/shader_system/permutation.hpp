#pragma once

#include <string>
#include <utility>
#include <vector>

namespace aurore::shader_system {

// `-D<key>=<value>` pairs selecting one permutation of a shader.
using ShaderDefines = std::vector<std::pair<std::string, std::string>>;

// One permutation axis: a preprocessor key and the set of values it can
// take (each compiled as `-D<name>=<value>` to slangc). Declared by hand
// per shader (see the sibling `<shader>.slang.json` format decided in
// plan.md) — there is no automatic discovery of permutation keys from
// shader source.
struct PermutationKey {
    std::string name;
    std::vector<std::string> values;
};

// One concrete combination of key/value pairs, in the same order as the
// PermutationKey list it was enumerated from. An empty `defines` list
// means "compile with no -D flags at all" (the common case: a shader
// with no permutation keys declared).
struct PermutationCombination {
    ShaderDefines defines;

    // Deterministic string identifying this combination, used both for
    // the compiled artifact's file name (per plan.md:
    // `<shader>.<KEY>=<VALUE>[,...].<format extension>`) and for cache keys. Empty for
    // the no-permutation combination.
    [[nodiscard]] std::string suffix() const;
};

// Enumerates the cartesian product of all given permutation keys' values,
// in declaration order (both key order and, within a key, value order) —
// deterministic and reproducible across runs, which matters for build
// caching. Zero keys yields exactly one PermutationCombination with an
// empty `defines` list (compile once, unconditionally). A key declared
// with zero values is invalid (a shader cannot be compiled for zero
// values of a declared axis) and results in std::invalid_argument.
[[nodiscard]] std::vector<PermutationCombination>
enumerate_permutations(const std::vector<PermutationKey>& keys);

} // namespace aurore::shader_system
