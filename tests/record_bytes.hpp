#pragma once

// Byte equality of two GPU records: what reaches a shader is their bytes, so a test that expects
// "the same record" compares those and not the float values (0.0 == -0.0, NaN != NaN).

#include <algorithm>
#include <span>
#include <type_traits>

namespace aurore::test {

template <typename Record>
    requires std::is_trivially_copyable_v<Record>
[[nodiscard]] bool same_bytes(const Record& a, const Record& b) {
    return std::ranges::equal(std::as_bytes(std::span(&a, 1)), std::as_bytes(std::span(&b, 1)));
}

} // namespace aurore::test
