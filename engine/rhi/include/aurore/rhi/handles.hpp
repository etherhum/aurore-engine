#pragma once

#include <cstdint>

namespace aurore::rhi {

// Opaque, backend-agnostic resource handles (ADR-0003: no backend type appears here). A handle
// is an identifier; 0 is invalid, and every operation goes through Device.
template <typename Tag> struct Handle {
    std::uint64_t id = 0;

    [[nodiscard]] constexpr bool valid() const noexcept {
        return id != 0;
    }

    friend constexpr bool operator==(const Handle&, const Handle&) noexcept = default;
};

struct BufferTag {};
struct ImageTag {};
struct PipelineTag {};
struct MemoryTag {};

using BufferHandle = Handle<BufferTag>;
using ImageHandle = Handle<ImageTag>;
using PipelineHandle = Handle<PipelineTag>;
using MemoryHandle = Handle<MemoryTag>;

} // namespace aurore::rhi
