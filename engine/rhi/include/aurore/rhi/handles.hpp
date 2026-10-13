#pragma once

#include <cstdint>

namespace aurore::rhi {

// Opaque, backend-agnostic resource handles. Per ADR-0003, no Vulkan (or
// future backend) type may appear here. A handle is just an identifier;
// all operations happen through Device methods.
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

using BufferHandle = Handle<BufferTag>;
using ImageHandle = Handle<ImageTag>;
using PipelineHandle = Handle<PipelineTag>;

} // namespace aurore::rhi
