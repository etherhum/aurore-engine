#include "jolt_runtime.hpp"
#include <Jolt/Jolt.h>

#include <Jolt/Core/Factory.h>
#include <Jolt/RegisterTypes.h>
#include <cstddef>
#include <mutex>
#include <optional>
#include <stdexcept>

namespace aurore::physics {
namespace {

struct RegistrationState {
    std::mutex mutex;
    std::optional<JPH::Factory> factory;
    std::size_t leases = 0;
};

RegistrationState& registration_state() {
    static RegistrationState state;
    return state;
}

} // namespace

JoltRuntime::JoltRuntime() {
    auto& state = registration_state();
    const std::lock_guard lock(state.mutex);
    if (state.leases == 0) {
        if (JPH::Factory::sInstance != nullptr) {
            throw std::logic_error("Jolt factory is owned by another runtime");
        }
        JPH::RegisterDefaultAllocator();
        state.factory.emplace();
        JPH::Factory::sInstance = &*state.factory;
        try {
            JPH::RegisterTypes();
        } catch (...) {
            JPH::UnregisterTypes();
            JPH::Factory::sInstance = nullptr;
            state.factory.reset();
            throw;
        }
    }
    ++state.leases;
}

JoltRuntime::~JoltRuntime() {
    auto& state = registration_state();
    const std::lock_guard lock(state.mutex);
    if (--state.leases == 0) {
        JPH::UnregisterTypes();
        JPH::Factory::sInstance = nullptr;
        state.factory.reset();
    }
}

} // namespace aurore::physics
