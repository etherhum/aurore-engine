#pragma once

#include "../../editor/automation_socket.hpp"
#include "pipe_client.hpp"

namespace aurore::cli {

// connect_editor with another folder, peer or patience. options.timeout is not used:
// each transfer has its own deadline.
[[nodiscard]] std::unique_ptr<Connection>
connect_editor_socket(std::optional<std::uint32_t> pid, const editor::SocketOptions& options,
                      std::chrono::milliseconds limit = kConnectLimit);

} // namespace aurore::cli
