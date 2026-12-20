#pragma once

#include <aurore/render_graph/transient_pool.hpp>

#include <optional>

namespace aurore::editor {

struct RenderSize {
    int width;
    int height;
    bool operator==(const RenderSize&) const = default;
};

inline constexpr int kMaxRenderDimension = 4096;
inline constexpr double kMaxFixedStep = 0.25;

struct FrameOptions {
    std::optional<double> fixed_step;
    std::optional<RenderSize> render_size;
    std::optional<render_graph::TransientMode> transient_memory;
    std::optional<bool> async_compute;
};

} // namespace aurore::editor
