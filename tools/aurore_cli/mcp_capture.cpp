#include "mcp_capture.hpp"

#include <nlohmann/json.hpp>
#include <stdexcept>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <random>
#include <span>
#include <vector>

namespace aurore::cli {
namespace {

void create_private_directory(const std::filesystem::path& path) {
    HANDLE raw = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &raw)) {
        throw std::runtime_error("Cannot identify the capture owner");
    }
    const std::unique_ptr<void, decltype(&CloseHandle)> token(raw, CloseHandle);
    alignas(TOKEN_USER) std::array<std::byte, sizeof(TOKEN_USER) + SECURITY_MAX_SID_SIZE> user{};
    DWORD needed = 0;
    if (!GetTokenInformation(token.get(), TokenUser, user.data(), static_cast<DWORD>(user.size()),
                             &needed)) {
        throw std::runtime_error("Cannot read the capture owner SID");
    }

    // Only the current user, including on the PNG the editor will create.
    alignas(ACL)
        std::array<std::byte, sizeof(ACL) + sizeof(ACCESS_ALLOWED_ACE) + SECURITY_MAX_SID_SIZE>
            bytes{};
    auto* acl = reinterpret_cast<ACL*>(bytes.data());
    SECURITY_DESCRIPTOR descriptor{};
    SECURITY_ATTRIBUTES security{sizeof(SECURITY_ATTRIBUTES), &descriptor, FALSE};
    if (!InitializeAcl(acl, static_cast<DWORD>(bytes.size()), ACL_REVISION) ||
        !AddAccessAllowedAceEx(acl, ACL_REVISION, OBJECT_INHERIT_ACE | CONTAINER_INHERIT_ACE,
                               FILE_ALL_ACCESS,
                               reinterpret_cast<TOKEN_USER*>(user.data())->User.Sid) ||
        !InitializeSecurityDescriptor(&descriptor, SECURITY_DESCRIPTOR_REVISION) ||
        !SetSecurityDescriptorDacl(&descriptor, TRUE, acl, FALSE) ||
        !SetSecurityDescriptorControl(&descriptor, SE_DACL_PROTECTED, SE_DACL_PROTECTED) ||
        !CreateDirectoryW(path.c_str(), &security)) {
        throw std::runtime_error("Cannot create a private capture directory");
    }
}

std::string base64(std::span<const std::uint8_t> bytes) {
    constexpr std::string_view alphabet =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string text;
    text.reserve((bytes.size() + 2) / 3 * 4);
    for (std::size_t i = 0; i < bytes.size(); i += 3) {
        const auto remaining = bytes.size() - i;
        const unsigned a = bytes[i];
        const unsigned b = remaining > 1 ? bytes[i + 1] : 0U;
        const unsigned c = remaining > 2 ? bytes[i + 2] : 0U;
        text.push_back(alphabet[a >> 2]);
        text.push_back(alphabet[((a & 3U) << 4) | (b >> 4)]);
        text.push_back(remaining > 1 ? alphabet[((b & 15U) << 2) | (c >> 6)] : '=');
        text.push_back(remaining > 2 ? alphabet[c & 63U] : '=');
    }
    return text;
}

} // namespace

void McpCapture::Close::operator()(void* handle) const noexcept {
    CloseHandle(handle);
}

McpCapture::McpCapture() {
    std::random_device random;
    directory_ =
        std::filesystem::absolute(std::filesystem::temp_directory_path()) /
        std::format("aurore-mcp-{:08x}{:08x}{:08x}{:08x}", random(), random(), random(), random());
    file_ = directory_ / "viewport.png";
    create_private_directory(directory_);
    // Deny renames while the editor writes the file and the bridge reads it.
    const auto handle = CreateFileW(
        directory_.c_str(), FILE_READ_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
        OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
    BY_HANDLE_FILE_INFORMATION info{};
    if (handle != INVALID_HANDLE_VALUE) {
        pin_.reset(handle);
    }
    if (!pin_ || !GetFileInformationByHandle(pin_.get(), &info) ||
        (info.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0) {
        pin_.reset();
        RemoveDirectoryW(directory_.c_str());
        throw std::runtime_error("Cannot lock the temporary capture directory");
    }
}

McpCapture::~McpCapture() {
    DeleteFileW(file_.c_str());
    pin_.reset();
    RemoveDirectoryW(directory_.c_str());
}

nlohmann::json McpCapture::image() const {
    // Check and read the same handle. Never follow links or read another file
    // named in the command reply. A failed operation returns no image.
    const auto raw = CreateFileW(file_.c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING,
                                 FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
    if (raw == INVALID_HANDLE_VALUE) {
        throw std::runtime_error("Cannot open the captured PNG");
    }
    const std::unique_ptr<void, Close> file(raw);
    BY_HANDLE_FILE_INFORMATION info{};
    constexpr DWORD kMaxBytes = 32 * 1024 * 1024;
    if (!GetFileInformationByHandle(file.get(), &info) ||
        (info.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) != 0 ||
        info.nNumberOfLinks != 1 || info.nFileSizeHigh != 0 || info.nFileSizeLow > kMaxBytes) {
        throw std::runtime_error("Expected a single regular capture file of at most 32 MiB");
    }
    std::vector<std::uint8_t> bytes(info.nFileSizeLow);
    constexpr std::array<std::uint8_t, 8> signature{137, 80, 78, 71, 13, 10, 26, 10};
    constexpr std::array<std::uint8_t, 12> end{0, 0, 0, 0, 73, 69, 78, 68, 174, 66, 96, 130};
    DWORD count = 0;
    if (bytes.size() < signature.size() + end.size() ||
        !ReadFile(file.get(), bytes.data(), info.nFileSizeLow, &count, nullptr) ||
        count != info.nFileSizeLow || !std::ranges::starts_with(bytes, signature) ||
        !std::ranges::ends_with(bytes, end)) {
        throw std::runtime_error("Missing or incomplete PNG capture");
    }
    return {{"type", "image"}, {"mimeType", "image/png"}, {"data", base64(bytes)}};
}

#else
namespace aurore::cli {
void McpCapture::Close::operator()(void*) const noexcept {}
McpCapture::McpCapture() {
    throw std::runtime_error("MCP capture requires the Windows editor");
}
McpCapture::~McpCapture() = default;
nlohmann::json McpCapture::image() const {
    throw std::runtime_error("MCP capture requires the Windows editor");
}
#endif

std::string McpCapture::path() const {
    const auto text = file_.u8string();
    return {text.begin(), text.end()};
}

} // namespace aurore::cli
