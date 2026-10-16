#include <aurore/platform/file_dialog.hpp>

#include <string_view>
#include <utility>

namespace aurore::platform {

namespace {

constexpr std::string_view kBlank = " \t\r\n";

std::string_view trim(std::string_view text) {
    const std::size_t first = text.find_first_not_of(kBlank);
    if (first == std::string_view::npos) {
        return {};
    }
    const std::size_t last = text.find_last_not_of(kBlank);
    return text.substr(first, last - first + 1);
}

// Non-blank ';'-separated tokens of `pattern`, trimmed, in order.
std::vector<std::string_view> pattern_tokens(std::string_view pattern) {
    std::vector<std::string_view> tokens;
    while (!pattern.empty()) {
        const std::size_t separator = pattern.find(';');
        const std::string_view token = trim(pattern.substr(0, separator));
        if (!token.empty()) {
            tokens.push_back(token);
        }
        if (separator == std::string_view::npos) {
            break;
        }
        pattern.remove_prefix(separator + 1);
    }
    return tokens;
}

} // namespace

std::vector<FileFilter> usable_filters(std::span<const FileFilter> filters) {
    std::vector<FileFilter> usable;
    usable.reserve(filters.size());
    for (const FileFilter& filter : filters) {
        const std::vector<std::string_view> tokens = pattern_tokens(filter.pattern);
        if (trim(filter.name).empty() || tokens.empty()) {
            continue;
        }
        std::string pattern;
        for (const std::string_view token : tokens) {
            if (!pattern.empty()) {
                pattern += ';';
            }
            pattern += token;
        }
        usable.push_back({.name = filter.name, .pattern = std::move(pattern)});
    }
    return usable;
}

std::string default_extension(std::span<const FileFilter> filters) {
    const std::vector<FileFilter> usable = usable_filters(filters);
    if (usable.empty()) {
        return {};
    }
    constexpr std::string_view kPrefix = "*.";
    for (const std::string_view token : pattern_tokens(usable.front().pattern)) {
        if (!token.starts_with(kPrefix)) {
            continue;
        }
        const std::string_view extension = token.substr(kPrefix.size());
        if (!extension.empty() && extension.find_first_of("*?") == std::string_view::npos) {
            return std::string(extension);
        }
    }
    return {};
}

std::string leaf_file_name(std::string_view name) {
    const std::size_t separator = name.find_last_of("/\\");
    if (separator != std::string_view::npos) {
        name.remove_prefix(separator + 1);
    }
    return std::string(name);
}

} // namespace aurore::platform
