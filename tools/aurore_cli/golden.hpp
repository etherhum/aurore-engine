#pragma once
#include <span>
#include <string>
#include <string_view>

namespace aurore::cli {
int golden(std::span<const std::string> args);
unsigned long launch_editor(const std::wstring& options);
std::wstring quoted_path(std::wstring_view path);
} // namespace aurore::cli
