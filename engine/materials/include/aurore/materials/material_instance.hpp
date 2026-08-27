#pragma once

#include <aurore/materials/material_params.hpp>
#include <aurore/rhi/device.hpp>
#include <aurore/rhi/handles.hpp>

#include <cstdint>

namespace aurore::materials {

// A material's shader/pipeline reference plus a small set of GPU-backed
// parameters (spec 0006, R1). Owns one slot in the engine's material
// parameter storage buffer (allocated via Device::create_material) for
// its entire lifetime; destroying a MaterialInstance schedules that
// slot's deferred free (Device::destroy_material, mirrors
// destroy_texture's pattern, R4).
//
// Move-only (owns a GPU-side slot - copying would create two owners of
// the same slot index). Not thread-safe; construct/destroy/update from
// a single thread, consistent with the rest of the RHI's usage pattern
// in this codebase (samples call Device methods from the main/render
// thread only).
class MaterialInstance {
public:
    MaterialInstance(rhi::Device& device, rhi::PipelineHandle pipeline,
                     const MaterialParams& params)
        : device_(&device), pipeline_(pipeline), params_(params) {
        material_index_ = device_->create_material(&params_, sizeof(params_));
    }

    ~MaterialInstance() {
        if (device_ != nullptr) {
            device_->destroy_material(material_index_);
        }
    }

    MaterialInstance(const MaterialInstance&) = delete;
    MaterialInstance& operator=(const MaterialInstance&) = delete;

    MaterialInstance(MaterialInstance&& other) noexcept
        : device_(other.device_), pipeline_(other.pipeline_),
          material_index_(other.material_index_), params_(other.params_) {
        other.device_ = nullptr;
    }

    MaterialInstance& operator=(MaterialInstance&& other) noexcept {
        if (this != &other) {
            if (device_ != nullptr) {
                device_->destroy_material(material_index_);
            }
            device_ = other.device_;
            pipeline_ = other.pipeline_;
            material_index_ = other.material_index_;
            params_ = other.params_;
            other.device_ = nullptr;
        }
        return *this;
    }

    // Overwrites this material's GPU-side parameters in place (same
    // slot, no reallocation).
    void set_params(const MaterialParams& params) {
        params_ = params;
        device_->update_material(material_index_, &params_, sizeof(params_));
    }

    [[nodiscard]] const MaterialParams& params() const noexcept {
        return params_;
    }
    [[nodiscard]] std::uint32_t material_index() const noexcept {
        return material_index_;
    }
    [[nodiscard]] rhi::PipelineHandle pipeline() const noexcept {
        return pipeline_;
    }

private:
    rhi::Device* device_ = nullptr;
    rhi::PipelineHandle pipeline_;
    std::uint32_t material_index_ = 0;
    MaterialParams params_;
};

} // namespace aurore::materials
