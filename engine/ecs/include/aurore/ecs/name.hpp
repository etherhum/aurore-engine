#pragma once

#include <cstddef>
#include <string>
#include <string_view>

namespace aurore::ecs {

// Maximum stored name length in UTF-8 bytes (ADR-0018 section 1, human-approved
// 2026-10-15).
inline constexpr std::size_t kMaxNameBytes = 63;

// Optional human-readable authoring label (spec 0019 R1). Display data only:
// never an identity, never used to look an entity up, duplicates are allowed.
// An entity with no Name component is "unnamed"; tools show their own fallback.
// Every writer must store the result of normalize_name(), which is also what the
// scene loader applies - there is no second validator.
struct Name {
    std::string value;
};

// Canonical form of a user-supplied or file-supplied name:
//  - ASCII control characters (< 0x20, 0x7F) are dropped;
//  - leading and trailing ASCII spaces are trimmed;
//  - the result is truncated to at most kMaxNameBytes at a code-point boundary
//    (trailing spaces exposed by the cut are trimmed again, so the function is
//    idempotent);
//  - input that is not well-formed UTF-8 (overlong, surrogate, > U+10FFFF,
//    truncated or stray continuation bytes) yields an empty result.
// An empty result means "unnamed": callers remove the Name component.
[[nodiscard]] std::string normalize_name(std::string_view raw);

} // namespace aurore::ecs
