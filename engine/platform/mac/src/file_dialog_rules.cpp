#include "file_dialog_rules.hpp"

#include <aurore/core/utf8.hpp>

#include <CoreFoundation/CoreFoundation.h>
#include <algorithm>
#include <cstddef>
#include <fnmatch.h>
#include <system_error>

namespace aurore::platform::mac {

namespace {

std::string composed_text(const std::string& text) {
    CFMutableStringRef buffer = CFStringCreateMutable(kCFAllocatorDefault, 0);
    CFStringAppendCString(buffer, text.c_str(), kCFStringEncodingUTF8);
    CFStringNormalize(buffer, kCFStringNormalizationFormC);
    const CFIndex length = CFStringGetLength(buffer);
    std::string result(
        static_cast<std::size_t>(CFStringGetMaximumSizeForEncoding(length, kCFStringEncodingUTF8)),
        '\0');
    CFIndex used = 0;
    CFStringGetBytes(buffer, CFRangeMake(0, length), kCFStringEncodingUTF8, 0, false,
                     reinterpret_cast<UInt8*>(result.data()), static_cast<CFIndex>(result.size()),
                     &used);
    CFRelease(buffer);
    result.resize(static_cast<std::size_t>(used));
    return result;
}

} // namespace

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

std::filesystem::path composed_path(const std::filesystem::path& path) {
    std::filesystem::path composed = core::path_from_utf8(composed_text(core::to_utf8(path)));
    std::error_code ec;
    const bool reachable = std::filesystem::exists(composed, ec) ||
                           (!std::filesystem::exists(path, ec) &&
                            std::filesystem::is_directory(composed.parent_path(), ec));
    return reachable ? composed : path;
}

} // namespace aurore::platform::mac
