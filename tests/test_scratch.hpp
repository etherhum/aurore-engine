#pragma once

#include <aurore/assets/asset_id.hpp>

#include <filesystem>
#include <string>
#include <system_error>

namespace aurore::test {

// Per-process scratch root under the system temp directory. Concurrent test
// processes (ctest -j, several CI runners on one machine) never share
// intermediate files; the root is removed when the process exits.
inline const std::filesystem::path& process_scratch_root() {
    struct Root {
        std::filesystem::path path = std::filesystem::temp_directory_path() /
                                     ("aurore_tests_" + assets::AssetId::generate().to_string());
        Root() = default;
        Root(const Root&) = delete;
        Root& operator=(const Root&) = delete;
        Root(Root&&) = delete;
        Root& operator=(Root&&) = delete;
        ~Root() {
            std::error_code ignored;
            std::filesystem::remove_all(path, ignored);
        }
    };
    static const Root root;
    return root.path;
}

} // namespace aurore::test
