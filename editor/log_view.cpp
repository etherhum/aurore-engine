#include "log_view.hpp"

#include <algorithm>
#include <iterator>
#include <utility>

namespace aurore::editor {

namespace {

// ASCII only: the bytes of other characters compare as they are.
char lower(char c) noexcept {
    return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
}

bool contains(std::string_view text, std::string_view lower_case) noexcept {
    return !std::ranges::search(text, lower_case, {}, lower).empty();
}

} // namespace

LogSeverity log_severity(std::string_view level) noexcept {
    if (level == "trace" || level == "debug") {
        return LogSeverity::Detail;
    }
    if (level == "warning") {
        return LogSeverity::Warning;
    }
    if (level == "error" || level == "critical") {
        return LogSeverity::Error;
    }
    return LogSeverity::Info;
}

void LogView::add(std::vector<core::LogLine> lines) {
    if (lines.empty()) {
        return;
    }
    cursor_ = lines.back().sequence;
    lines_.insert(lines_.end(), std::make_move_iterator(lines.begin()),
                  std::make_move_iterator(lines.end()));
    if (lines_.size() > capacity_) {
        lines_.erase(lines_.begin(),
                     lines_.begin() + static_cast<std::ptrdiff_t>(lines_.size() - capacity_));
    }
    refresh();
}

void LogView::clear() noexcept {
    lines_.clear();
    shown_.clear();
}

void LogView::set_filter(LogSeverity least, std::string_view search) {
    std::string wanted(search);
    std::ranges::transform(wanted, wanted.begin(), lower);
    if (least == least_ && wanted == search_) {
        return;
    }
    least_ = least;
    search_ = std::move(wanted);
    refresh();
}

void LogView::refresh() {
    shown_.clear();
    for (std::size_t i = 0; i < lines_.size(); ++i) {
        const core::LogLine& line = lines_[i];
        if (log_severity(line.level) >= least_ &&
            (search_.empty() || contains(line.category, search_) ||
             contains(line.message, search_))) {
            shown_.push_back(i);
        }
    }
}

} // namespace aurore::editor
