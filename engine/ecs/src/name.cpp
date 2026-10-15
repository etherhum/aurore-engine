#include "aurore/ecs/name.hpp"

#include <array>
#include <cstdint>

namespace aurore::ecs {

namespace {

constexpr unsigned kAsciiLimit = 0x80U;
constexpr unsigned kContinuationMask = 0xC0U;
constexpr unsigned kContinuationTag = 0x80U;
constexpr unsigned kContinuationPayloadMask = 0x3FU;
constexpr unsigned kContinuationPayloadBits = 6U;
constexpr std::uint32_t kMaxCodePoint = 0x10FFFFU;
constexpr std::uint32_t kSurrogateFirst = 0xD800U;
constexpr std::uint32_t kSurrogateLast = 0xDFFFU;
constexpr unsigned char kDelete = 0x7FU;
constexpr unsigned char kFirstPrintable = 0x20U;

// One UTF-8 lead-byte class: the bits that select it, the payload bits it
// carries, the sequence length and the smallest code point that needs it
// (shorter encodings of a smaller value are overlong and rejected).
struct LeadClass {
    unsigned mask;
    unsigned tag;
    unsigned payload_mask;
    std::size_t length;
    std::uint32_t minimum;
};

constexpr std::array<LeadClass, 3> kLeadClasses{{
    {.mask = 0xE0U, .tag = 0xC0U, .payload_mask = 0x1FU, .length = 2, .minimum = 0x80U},
    {.mask = 0xF0U, .tag = 0xE0U, .payload_mask = 0x0FU, .length = 3, .minimum = 0x800U},
    {.mask = 0xF8U, .tag = 0xF0U, .payload_mask = 0x07U, .length = 4, .minimum = 0x10000U},
}};

// Length of the well-formed UTF-8 sequence starting at text[index], or 0 when the
// bytes there are not well-formed (stray continuation, truncated, overlong,
// surrogate or above U+10FFFF).
[[nodiscard]] std::size_t utf8_sequence_length(std::string_view text, std::size_t index) noexcept {
    const auto lead = static_cast<unsigned char>(text[index]);
    if (lead < kAsciiLimit) {
        return 1;
    }

    for (const LeadClass& lead_class : kLeadClasses) {
        if ((lead & lead_class.mask) != lead_class.tag) {
            continue;
        }
        if (index + lead_class.length > text.size()) {
            return 0;
        }

        std::uint32_t code_point = lead & lead_class.payload_mask;
        for (std::size_t offset = 1; offset < lead_class.length; ++offset) {
            const auto continuation = static_cast<unsigned char>(text[index + offset]);
            if ((continuation & kContinuationMask) != kContinuationTag) {
                return 0;
            }
            code_point = (code_point << kContinuationPayloadBits) |
                         (continuation & kContinuationPayloadMask);
        }

        const bool surrogate = code_point >= kSurrogateFirst && code_point <= kSurrogateLast;
        if (code_point < lead_class.minimum || code_point > kMaxCodePoint || surrogate) {
            return 0;
        }
        return lead_class.length;
    }
    return 0; // Stray continuation byte or an invalid lead byte.
}

} // namespace

std::string normalize_name(std::string_view raw) {
    std::string result;
    bool truncated = false;

    for (std::size_t index = 0; index < raw.size();) {
        const std::size_t length = utf8_sequence_length(raw, index);
        if (length == 0) {
            return {}; // Not well-formed UTF-8: the whole name is rejected.
        }

        const auto first = static_cast<unsigned char>(raw[index]);
        const bool control = length == 1 && (first < kFirstPrintable || first == kDelete);
        const bool leading_space = length == 1 && first == ' ' && result.empty();
        if (!control && !leading_space && !truncated) {
            if (result.size() + length > kMaxNameBytes) {
                truncated = true; // Keep validating the rest, but stop collecting.
            } else {
                result.append(raw.substr(index, length));
            }
        }
        index += length;
    }

    while (!result.empty() && result.back() == ' ') {
        result.pop_back();
    }
    return result;
}

} // namespace aurore::ecs
