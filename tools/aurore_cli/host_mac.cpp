#include <stdexcept>

#include "host.hpp"

namespace aurore::cli {

std::filesystem::path editor_program() {
    throw std::runtime_error("The editor does not run on macOS yet: scenarios and golden images "
                             "need the Windows editor");
}

std::uint32_t launch_editor(std::span<const std::string> /*args*/) {
    static_cast<void>(editor_program());
    return 1;
}

bool binary_stdio() {
    return true;
}

} // namespace aurore::cli
