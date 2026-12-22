#include "pipe_client.hpp"

#include <array>
#include <stdexcept>
#include <utility>

#include "../../editor/automation_rpc.hpp"

namespace aurore::cli {
namespace {

// Use a single deadline across all chunks, even if a peer keeps sending bytes.
std::string read_reply(Connection& connection, Connection::Clock::time_point deadline) {
    std::string line;
    std::array<char, 8192> chunk{};
    for (;;) {
        const auto count = connection.read(chunk, deadline);
        if (count == 0) {
            throw std::runtime_error("Editor disconnected before sending a complete reply");
        }
        const std::string_view bytes(chunk.data(), count);
        const auto lf = bytes.find('\n');
        line.append(bytes.substr(0, lf));
        if (line.size() > editor::kAutomationLimit) {
            throw std::runtime_error("Editor reply exceeds the automation limit");
        }
        if (lf != std::string_view::npos) {
            if (lf + 1 != count) {
                throw std::runtime_error("Unexpected bytes after editor reply");
            }
            if (line.ends_with('\r')) {
                line.pop_back();
            }
            return line;
        }
    }
}

} // namespace

PipeClient::PipeClient(std::optional<std::uint32_t> pid) : PipeClient(connect_editor(pid)) {}

PipeClient::PipeClient(std::unique_ptr<Connection> connection, std::chrono::milliseconds limit)
    : connection_(std::move(connection)), limit_(limit), pid_(connection_->pid()) {}

std::string PipeClient::exchange(std::string_view request) {
    if (!connection_) {
        throw std::runtime_error("Editor connection is closed");
    }
    if (request.size() > editor::kAutomationLimit || request.contains('\n')) {
        throw std::runtime_error("Expected one automation request of at most 1 MiB");
    }
    std::string line(request);
    line.push_back('\n');
    // Keep the connection only on a complete exchange. A late reply after a
    // timeout must never be confused with the response to another command.
    auto active = std::move(connection_);
    const auto deadline = Connection::Clock::now() + limit_;
    active->write(line, deadline);
    auto reply = read_reply(*active, deadline);
    connection_ = std::move(active);
    return reply;
}

} // namespace aurore::cli
