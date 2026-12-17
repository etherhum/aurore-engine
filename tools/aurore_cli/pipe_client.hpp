#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

namespace aurore::cli {

// One local editor session. Without a PID exactly one editor must be running.
class PipeClient {
public:
    explicit PipeClient(std::optional<std::uint32_t> pid);
    [[nodiscard]] std::uint32_t pid() const noexcept {
        return pid_;
    }

    // One request and one response, both without their line delimiter. A failed
    // exchange may already have executed the command. Never replay it.
    [[nodiscard]] std::string exchange(std::string_view request);

private:
    struct Close {
        void operator()(void* handle) const noexcept;
    };
    std::unique_ptr<void, Close> pipe_;
    std::uint32_t pid_ = 0;
};

} // namespace aurore::cli
