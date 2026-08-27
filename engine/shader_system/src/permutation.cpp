#include <aurore/shader_system/permutation.hpp>

#include <sstream>
#include <stdexcept>

namespace aurore::shader_system {

std::string PermutationCombination::suffix() const {
    std::ostringstream out;
    for (std::size_t i = 0; i < defines.size(); ++i) {
        if (i != 0) {
            out << ',';
        }
        out << defines[i].first << '=' << defines[i].second;
    }
    return out.str();
}

std::vector<PermutationCombination>
enumerate_permutations(const std::vector<PermutationKey>& keys) {
    // Start with a single, empty combination (the "no permutations"
    // case). Each key expands every existing partial combination by
    // every one of its values, in declaration order — this keeps the
    // final ordering fully deterministic (key order, then value order),
    // which matters for build caching/reproducibility.
    std::vector<PermutationCombination> combinations;
    combinations.emplace_back();

    for (const PermutationKey& key : keys) {
        if (key.values.empty()) {
            throw std::invalid_argument("aurore::shader_system: permutation key '" + key.name +
                                        "' has no values");
        }

        std::vector<PermutationCombination> expanded;
        expanded.reserve(combinations.size() * key.values.size());

        for (const PermutationCombination& base : combinations) {
            for (const std::string& value : key.values) {
                PermutationCombination next = base;
                next.defines.emplace_back(key.name, value);
                expanded.push_back(std::move(next));
            }
        }

        combinations = std::move(expanded);
    }

    return combinations;
}

} // namespace aurore::shader_system
