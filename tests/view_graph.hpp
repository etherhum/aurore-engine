#pragma once

#include <aurore/render_graph/graph.hpp>
#include <aurore/scene_renderer/scene_renderer.hpp>

#include <cstdint>

#include "counting_device.hpp"

namespace aurore::test {

// Records a renderer's frame as the editor's views do: one graph per frame over a pool that
// outlives them, with persistent output and entity-id images.
class ViewGraph {
public:
    explicit ViewGraph(CountingDevice& device, std::uint32_t width = 64, std::uint32_t height = 64)
        : device_(device), pool_(device), color(create(rhi::Format::R8G8B8A8_SRGB, width, height)),
          ids(create(rhi::Format::R32G32_UINT, width, height)) {}
    ~ViewGraph() {
        device_.destroy_image(color);
        device_.destroy_image(ids);
    }
    ViewGraph(const ViewGraph&) = delete;
    ViewGraph& operator=(const ViewGraph&) = delete;
    ViewGraph(ViewGraph&&) = delete;
    ViewGraph& operator=(ViewGraph&&) = delete;

    // The whole frame into `color` and `ids`; `view` without its images.
    void record(scene_renderer::SceneRenderer& renderer, rhi::CommandList& cmd,
                scene_renderer::ViewDesc view = {}) {
        pool_.begin_frame();
        render_graph::RenderGraph graph(pool_);
        view.color = import_output(graph, color, rhi::ResourceState::ShaderReadOnly);
        view.entity_id = import_output(graph, ids, rhi::ResourceState::ColorAttachmentWrite);
        execute(graph, renderer, cmd, view);
        written_ = true;
    }
    // Only what comes before the scene: nothing reads the output, so the graph drops the scene and
    // the post pass.
    void record_prepasses(scene_renderer::SceneRenderer& renderer, rhi::CommandList& cmd) {
        pool_.begin_frame();
        render_graph::RenderGraph graph(pool_);
        const render_graph::GraphImageHandle unused = graph.create_image(
            "unused", {.width = 1, .height = 1, .format = rhi::Format::R8G8B8A8_SRGB});
        execute(graph, renderer, cmd, {.color = unused, .entity_id = unused});
    }

private:
    [[nodiscard]] rhi::ImageHandle create(rhi::Format format, std::uint32_t width,
                                          std::uint32_t height) {
        return device_.create_image({.width = width,
                                     .height = height,
                                     .format = format,
                                     .usage = rhi::ImageUsage::ColorAttachment});
    }
    [[nodiscard]] render_graph::GraphImageHandle import_output(render_graph::RenderGraph& graph,
                                                               rhi::ImageHandle image,
                                                               rhi::ResourceState rest) const {
        return graph.import_image("output",
                                  {.image = image,
                                   .initial_state = written_ ? rest : rhi::ResourceState::Undefined,
                                   .final_state = rest});
    }
    static void execute(render_graph::RenderGraph& graph, scene_renderer::SceneRenderer& renderer,
                        rhi::CommandList& cmd, const scene_renderer::ViewDesc& view) {
        renderer.add_passes(graph, view);
        graph.compile();
        graph.execute(cmd);
    }

    CountingDevice& device_;
    render_graph::TransientPool pool_;
    bool written_ = false;

public:
    const rhi::ImageHandle color;
    const rhi::ImageHandle ids;
};

} // namespace aurore::test
