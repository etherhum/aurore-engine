#pragma once

#include <aurore/rhi/device.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace aurore::editor {

// Preview and viewport share the device but only the latter belongs in Renderer.
[[nodiscard]] inline bool show_gpu_pass(const rhi::GpuPassTiming& pass) {
    return !pass.name.starts_with("Preview ");
}

[[nodiscard]] inline std::string gpu_duration(const rhi::GpuPassTiming& pass) {
    return pass.milliseconds ? std::format("{:.3f}", *pass.milliseconds) : "n/a";
}

// The row of a pass: its own, or one for all that build the sky's light, a few in each frame.
[[nodiscard]] inline std::string_view gpu_row_name(std::string_view pass) {
    constexpr std::array<std::string_view, 5> kSkyLight = {
        "Sky cube", "Clear sky diffuse", "Sky diffuse", "Sky specular", "Sky light fade"};
    const bool sky_light = std::ranges::any_of(
        kSkyLight, [&](std::string_view prefix) { return pass.starts_with(prefix); });
    return sky_light ? "Sky light" : pass;
}

// The times of the viewport's passes, averaged per frame over kFrames of them. A pass that does not
// run in every frame keeps its row, so the list neither changes its length nor its numbers from one
// frame to the next.
class GpuTimingRows {
public:
    static constexpr std::uint32_t kFrames = 60;

    void add_frame(std::span<const rhi::GpuPassTiming> passes) {
        std::size_t next = 0; // where a row that is new belongs: after the last pass's
        bool any = false;
        for (const rhi::GpuPassTiming& pass : passes) {
            if (!show_gpu_pass(pass)) {
                continue;
            }
            any = true;
            const std::string_view name = gpu_row_name(pass.name);
            auto row = std::ranges::find(sums_, name, &rhi::GpuPassTiming::name);
            if (row == sums_.end()) {
                row = sums_.insert(sums_.begin() + static_cast<std::ptrdiff_t>(next),
                                   {.name = std::string(name), .milliseconds = std::nullopt});
            }
            if (pass.milliseconds) {
                row->milliseconds = row->milliseconds.value_or(0.0) + *pass.milliseconds;
            }
            next = static_cast<std::size_t>(row - sums_.begin()) + 1;
        }
        if (!any) {
            return; // a frame that did not draw the viewport, or no profiling
        }
        ++frames_;
        if (rows_.empty() || frames_ == kFrames) {
            rows_ = sums_;
            for (rhi::GpuPassTiming& row : rows_) {
                if (row.milliseconds) {
                    *row.milliseconds /= frames_;
                }
            }
        }
        if (frames_ == kFrames) {
            sums_.clear();
            frames_ = 0;
        }
    }

    // In recording order. Changes once in kFrames frames; the first frame shows at once.
    [[nodiscard]] std::span<const rhi::GpuPassTiming> rows() const noexcept {
        return rows_;
    }

private:
    std::vector<rhi::GpuPassTiming> sums_;
    std::vector<rhi::GpuPassTiming> rows_;
    std::uint32_t frames_ = 0; // in sums_
};

} // namespace aurore::editor
