#pragma once

#include "metal_common.hpp"

namespace aurore::rhi {

// The residency set of a device: the GPU may only use what it holds. A heap stands for everything
// placed in it. Changes count from the next commit(), which every submission calls first.
class MetalResidency {
public:
    explicit MetalResidency(MTL::Device& device) {
        const auto desc = make_descriptor<MTL::ResidencySetDescriptor>();
        NS::Error* error = nullptr;
        MTL::ResidencySet* const set = device.newResidencySet(desc.get(), &error);
        set_ = own(set, "residency set", error);
    }

    [[nodiscard]] const MTL::ResidencySet& set() const {
        return *set_.get();
    }

    void add(const MTL::Allocation* allocation) {
        set_->addAllocation(allocation);
        changed_ = true;
    }
    // Only once the GPU has finished with `allocation`.
    void remove(const MTL::Allocation* allocation) {
        set_->removeAllocation(allocation);
        changed_ = true;
    }
    void commit() {
        if (changed_) {
            set_->commit();
            changed_ = false;
        }
    }

private:
    Ref<MTL::ResidencySet> set_;
    bool changed_ = false;
};

} // namespace aurore::rhi
