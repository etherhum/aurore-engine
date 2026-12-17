#pragma once

// The error policy (ADR-0042 Decision 4): an expected failure at a module boundary (I/O, parsing,
// validation, import) returns std::expected<T, core::Error>. Exceptions and asserts are kept for
// broken invariants and fatal states (device lost, out of memory).

#include <cstdint>
#include <string>
#include <string_view>

namespace aurore::core {

// What kind of failure an Error is, for callers that react differently (retry, report, migrate).
enum class ErrorCode : std::uint8_t {
    // A file or directory could not be opened, read, written, replaced or removed.
    Io,
    // The bytes are not the expected syntax (malformed JSON, a short or corrupt binary file).
    Parse,
    // The syntax is right but a value is refused (an out-of-range id, a duplicate GUID).
    Invalid,
    // A well-formed document this build cannot read (an unknown format version).
    Unsupported,
};

// One failure: a code and a human-readable message that names the file or value at fault.
struct Error {
    ErrorCode code = ErrorCode::Io;
    std::string message;

    friend bool operator==(const Error&, const Error&) = default;
};

[[nodiscard]] constexpr std::string_view to_string(ErrorCode code) noexcept {
    switch (code) {
    case ErrorCode::Io:
        return "io";
    case ErrorCode::Parse:
        return "parse";
    case ErrorCode::Invalid:
        return "invalid";
    case ErrorCode::Unsupported:
        return "unsupported";
    }
    return "unknown";
}

} // namespace aurore::core
