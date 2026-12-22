#pragma once
#include <iosfwd>
#include <span>
#include <string>

namespace aurore::cli {
[[nodiscard]] int golden(std::span<const std::string> args, std::ostream& out);
} // namespace aurore::cli
