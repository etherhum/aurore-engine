#pragma once

#include <aurore/lighting/atmosphere.hpp>
#include <aurore/lighting/environment.hpp>
#include <aurore/lighting/fog.hpp>
#include <aurore/scene_renderer/scene_renderer.hpp>

#include <cstdint>
#include <string_view>

#include "counting_device.hpp"

namespace aurore::test {

// What the frame begun by SceneRenderer::begin_frame gives every shading pass: its `frame`
// parameter block (shaders/frame_block.slang), read back from the recording device.
class FrameBlock {
public:
    FrameBlock(const CountingDevice& device, scene_renderer::SceneRenderer& renderer)
        : device_(device), values_({}, "frame", renderer.frame_block()) {}

    [[nodiscard]] lighting::EnvironmentParams environment() const {
        return device_.read_record<lighting::EnvironmentParams>(values_.range("environment"));
    }
    // The frame's own exposure; one that the GPU wrote cannot be read back.
    [[nodiscard]] scene_renderer::ExposureState exposure() const {
        return device_.read_record<scene_renderer::ExposureState>(values_.range("exposure"));
    }
    [[nodiscard]] lighting::AtmosphereParams atmosphere() const {
        return device_.read_record<lighting::AtmosphereParams>(values_.range("atmosphere"));
    }
    [[nodiscard]] lighting::FogParams fog() const {
        return device_.read_record<lighting::FogParams>(values_.range("fog"));
    }
    // The image a field names, or an invalid handle for the black stand-in of 1 x 1 texels.
    [[nodiscard]] rhi::ImageHandle image(std::string_view field) const {
        const rhi::ImageHandle image = values_.sampled(field);
        const rhi::SampledImageDesc* desc = device_.sampled_image_desc(image);
        return desc != nullptr && desc->width > 1 ? image : rhi::ImageHandle{};
    }
    // The buffer the diffuse coefficients come from, or an invalid handle when they are the
    // environment record's own.
    [[nodiscard]] rhi::BufferHandle sky_diffuse() const {
        const rhi::BufferRange diffuse = values_.range("environment_diffuse");
        const rhi::BufferRange record = values_.range("environment");
        return diffuse.buffer == record.buffer && diffuse.offset == record.offset
                   ? rhi::BufferHandle{}
                   : diffuse.buffer;
    }
    [[nodiscard]] const GroupBind& values() const {
        return values_;
    }

private:
    const CountingDevice& device_;
    GroupBind values_;
};

// The same for its `scene` parameter block (shaders/scene_block.slang): the records of what is
// drawn.
class SceneBlock {
public:
    SceneBlock(const CountingDevice& device, scene_renderer::SceneRenderer& renderer)
        : device_(device), values_({}, "scene", renderer.scene_block()) {}

    [[nodiscard]] gpu_layouts::MaterialParams material(std::uint32_t index) const {
        rhi::BufferRange record = values_.range("materials");
        record.offset += index * sizeof(gpu_layouts::MaterialParams);
        return device_.read_record<gpu_layouts::MaterialParams>(record);
    }
    [[nodiscard]] scene_renderer::TerrainParams terrain() const {
        return device_.read_record<scene_renderer::TerrainParams>(values_.range("terrain"));
    }
    [[nodiscard]] scene_renderer::VegetationParams vegetation() const {
        return device_.read_record<scene_renderer::VegetationParams>(values_.range("vegetation"));
    }

private:
    const CountingDevice& device_;
    GroupBind values_;
};

} // namespace aurore::test
