#pragma once

// The images the editor's UI draws (ADR-0047 Decision 3, 0047:T012): ImGui names a texture by an
// opaque 64-bit ImTextureID, and the editor's renderer resolves it here to a sampled view of an RHI
// image (a view, a thumbnail, a font atlas). ImGui-free, so editor core and the CPU tests use it.

#include <aurore/rhi/bind_group.hpp>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace aurore::editor::ui {

// What ImGui receives as an ImTextureID: the slot in its low 32 bits (plus one, so a token is never
// kNoImage, ImGui's "no texture") and the slot's generation in its high 32 bits. A token removed
// from its registry resolves to nothing from then on, even once its slot is reused (until the slot
// has been reused 2^32 times).
using ImageToken = std::uint64_t;
inline constexpr ImageToken kNoImage = 0;

// Maps tokens to views. It owns no image: whoever adds a view keeps the image alive and removes
// the token before destroying it. A draw recorded before that only needs the image to stay alive
// until its frame completes, which Device::destroy_image and destroy_texture already defer. Not
// thread-safe; the render thread uses it.
class ImageRegistry {
public:
    // A new token for `view`.
    [[nodiscard]] ImageToken add(const rhi::SampledTextureView& view);
    // Points a live token at another view (a rebuilt font atlas keeps its token). False, and
    // nothing changes, for a token that is not live.
    bool update(ImageToken token, const rhi::SampledTextureView& view);
    // Ends a token. False for a token that is not live.
    bool remove(ImageToken token);

    // The view of a live token; nothing for kNoImage, a removed token or one of another registry
    // whose slot does not exist here.
    [[nodiscard]] std::optional<rhi::SampledTextureView> find(ImageToken token) const;
    // Live tokens.
    [[nodiscard]] std::size_t size() const noexcept {
        return live_;
    }

private:
    struct Slot {
        rhi::SampledTextureView view;
        std::uint32_t generation = 1;
        bool live = false;
    };

    [[nodiscard]] const Slot* live_slot(ImageToken token) const;

    std::vector<Slot> slots_;
    std::vector<std::uint32_t> free_;
    std::size_t live_ = 0;
};

} // namespace aurore::editor::ui
