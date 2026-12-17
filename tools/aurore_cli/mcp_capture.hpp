#pragma once

#include <filesystem>
#include <memory>
#include <nlohmann/json_fwd.hpp>
#include <string>

namespace aurore::cli {

// One private output location per capture. Neither the MCP caller nor the
// editor's result can choose a file for the bridge to read.
class McpCapture {
public:
    McpCapture();
    ~McpCapture();
    McpCapture(const McpCapture&) = delete;
    McpCapture& operator=(const McpCapture&) = delete;

    [[nodiscard]] std::string path() const;
    [[nodiscard]] nlohmann::json image() const;

private:
    struct Close {
        void operator()(void* handle) const noexcept;
    };
    std::filesystem::path directory_;
    std::filesystem::path file_;
    std::unique_ptr<void, Close> pin_;
};

} // namespace aurore::cli
