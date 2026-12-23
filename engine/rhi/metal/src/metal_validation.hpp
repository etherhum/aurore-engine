#pragma once

#include <string>
#include <string_view>

namespace aurore::rhi {

// Asks for Metal's API validation, and sends the reports of its shader validation to the engine
// log. Metal reads its settings once, when the process makes its first device, and AppKit makes one
// with the first window. So a process with a window has to start with MTL_DEBUG_LAYER=1; without a
// window this call is enough. A value already in the environment wins.
//
// A wrong API call stops the process with Metal's message on stderr, so no run can miss one. Shader
// validation is slow, so only MTL_SHADER_VALIDATION=1 in the environment turns it on.
void enable_metal_validation();

[[nodiscard]] bool shader_validation_requested();

// Finds the reports of shader validation in the text the process writes to its stderr stream, and
// logs each one as an error under kValidationLogCategory. A report is a block between two lines of
// '='.
class MetalValidationReports {
public:
    void write(std::string_view text);

private:
    void end_line();

    std::string line_;
    std::string report_;
    bool open_ = false;
};

} // namespace aurore::rhi
