#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace aurore::cli {

// An open connection to one editor of the current user, over the endpoint of the
// operating system: pipe_client_win32.cpp and pipe_client_mac.cpp. Both transfers
// throw std::runtime_error on a failure or once `deadline` has passed.
class Connection {
public:
    using Clock = std::chrono::steady_clock;

    Connection() = default;
    virtual ~Connection() = default;
    Connection(const Connection&) = delete;
    Connection& operator=(const Connection&) = delete;
    Connection(Connection&&) = delete;
    Connection& operator=(Connection&&) = delete;

    [[nodiscard]] virtual std::uint32_t pid() const noexcept = 0;
    virtual void write(std::string_view bytes, Clock::time_point deadline) = 0;
    // Some bytes, or 0 once the editor has closed.
    [[nodiscard]] virtual std::size_t read(std::span<char> buffer, Clock::time_point deadline) = 0;
};

inline constexpr std::chrono::milliseconds kConnectLimit{3000};
inline constexpr std::chrono::milliseconds kExchangeLimit{15000};

// Without a PID exactly one editor must be running. Checks that the selected
// process is the one at the other end. Throws std::runtime_error.
[[nodiscard]] std::unique_ptr<Connection> connect_editor(std::optional<std::uint32_t> pid);

// One local editor session.
class PipeClient {
public:
    explicit PipeClient(std::optional<std::uint32_t> pid);
    explicit PipeClient(std::unique_ptr<Connection> connection,
                        std::chrono::milliseconds limit = kExchangeLimit);

    [[nodiscard]] std::uint32_t pid() const noexcept {
        return pid_;
    }

    // One request and one response, both without their line delimiter. A failed
    // exchange may already have executed the command. Never replay it.
    [[nodiscard]] std::string exchange(std::string_view request);

private:
    std::unique_ptr<Connection> connection_;
    std::chrono::milliseconds limit_;
    std::uint32_t pid_;
};

} // namespace aurore::cli
