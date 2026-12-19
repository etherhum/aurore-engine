#pragma once

#include <cstdint>
#include <functional>
#include <optional>
#include <vector>

#include "frame_options.hpp"

namespace aurore::rhi {
class Device;
}

namespace aurore::editor {

class CommandRegistry;

// Session diagnostics for the CLI and other clients of the same registry.
void register_session_commands(CommandRegistry& commands, const rhi::Device& device);

struct CapturedView {
    RenderSize size;
    std::vector<std::uint8_t> rgba;
};

// Reads the submitted post-pass target on demand, after panel finish_frame.
using CaptureView = std::function<std::optional<CapturedView>()>;
void register_capture_command(CommandRegistry& commands, CaptureView capture);

} // namespace aurore::editor
