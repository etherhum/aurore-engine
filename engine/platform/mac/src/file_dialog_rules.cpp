#include "file_dialog_rules.hpp"

#include <aurore/core/utf8.hpp>

#include <algorithm>
#include <cstddef>
#include <fnmatch.h>

namespace aurore::platform::mac {

bool matches_filter(const std::string& patterns, const std::string& name) {
    std::size_t begin = 0;
    while (begin <= patterns.size()) {
        const std::size_t end = std::min(patterns.find(';', begin), patterns.size());
        const std::string pattern = patterns.substr(begin, end - begin);
        if (pattern == "*.*" || fnmatch(pattern.c_str(), name.c_str(), FNM_CASEFOLD) == 0) {
            return true;
        }
        begin = end + 1;
    }
    return false;
}

std::string with_default_extension(std::string_view name, std::string_view extension) {
    std::string result(name);
    if (!name.empty() && !extension.empty() && !core::path_from_utf8(name).has_extension()) {
        result += '.';
        result += extension;
    }
    return result;
}

} // namespace aurore::platform::mac
