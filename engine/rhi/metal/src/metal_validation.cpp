#include "metal_validation.hpp"

#include <aurore/core/logging.hpp>
#include <aurore/rhi/device.hpp>

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <unistd.h>

namespace aurore::rhi {

namespace {

// A block that never closes is not a report.
constexpr std::size_t kMaxReport = std::size_t{64} * 1024;
constexpr std::size_t kMinRule = 20;

bool is_rule(std::string_view line) {
    return line.size() >= kMinRule && line.find_first_not_of('=') == std::string_view::npos;
}

// The process's stderr stream calls this with its lock held. The text still goes to stderr at once.
int write_through(void* reports, const char* text, int size) {
    int written = 0;
    while (written < size) {
        const ssize_t count =
            ::write(STDERR_FILENO, text + written, static_cast<std::size_t>(size - written));
        if (count < 0 && errno != EINTR) {
            break;
        }
        written += count > 0 ? static_cast<int>(count) : 0;
    }
    static_cast<MetalValidationReports*>(reports)->write({text, static_cast<std::size_t>(size)});
    return size;
}

// Metal prints the reports with fprintf(stderr), and has no callback for them. The system log hides
// their text. Replacing the stream, not the file descriptor, keeps what a crash writes.
void watch_stderr() {
    static MetalValidationReports reports;
    static FILE* const stream = [] {
        FILE* const opened = funopen(&reports, nullptr, write_through, nullptr, nullptr);
        if (opened != nullptr) {
            std::setvbuf(opened, nullptr, _IOLBF, 0);
            stderr = opened;
        }
        return opened;
    }();
    if (stream == nullptr) {
        AURORE_LOG_WARN("RHI", "Shader validation reports go to stderr only.");
    }
}

} // namespace

void enable_metal_validation() {
    setenv("MTL_DEBUG_LAYER", "1", 0);
    setenv("MTL_SHADER_VALIDATION_REPORT_TO_STDERR", "1", 0);
    watch_stderr();
}

bool shader_validation_requested() {
    const char* const value = std::getenv("MTL_SHADER_VALIDATION");
    return value != nullptr && std::string_view(value) != "0" && *value != '\0';
}

void MetalValidationReports::write(std::string_view text) {
    for (const char c : text) {
        if (c == '\n') {
            end_line();
        } else if (line_.size() < kMaxReport) {
            line_ += c;
        }
    }
}

void MetalValidationReports::end_line() {
    if (is_rule(line_)) {
        // Another library may draw such a line too: only a block about Metal is a report, and any
        // rule may open the next one.
        const bool found = open_ && report_.contains("Metal");
        if (found) {
            AURORE_LOG_ERROR(kValidationLogCategory, "{}", report_);
        }
        open_ = !found;
        report_.clear();
    } else if (open_) {
        report_ += report_.empty() ? "" : "\n";
        report_ += line_;
        if (report_.size() > kMaxReport) {
            open_ = false;
            report_.clear();
        }
    }
    line_.clear();
}

} // namespace aurore::rhi
