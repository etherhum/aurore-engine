#pragma once

// What every file of the Metal backend shares (ADR-0051 Decision 3). metal-cpp stays private to
// this directory.

#include <Foundation/Foundation.hpp>
#include <Metal/Metal.hpp>
#include <cstddef>
#include <stdexcept>
#include <string>
#include <string_view>

namespace aurore::rhi {

// Of a buffer bound at an offset: the largest alignment of a shader type (float4).
inline constexpr std::size_t kBufferOffsetAlignment = 16;

// An owned Metal object.
template <typename T> using Ref = NS::SharedPtr<T>;

// Frees what Metal autoreleases inside a scope. The engine's threads have no pool of their own, so
// every entry point that calls Metal opens one.
class AutoreleasePool {
public:
    AutoreleasePool() : pool_(NS::AutoreleasePool::alloc()->init()) {}
    ~AutoreleasePool() {
        pool_->release();
    }
    AutoreleasePool(const AutoreleasePool&) = delete;
    AutoreleasePool& operator=(const AutoreleasePool&) = delete;
    AutoreleasePool(AutoreleasePool&&) = delete;
    AutoreleasePool& operator=(AutoreleasePool&&) = delete;

private:
    NS::AutoreleasePool* pool_;
};

[[nodiscard]] inline std::string error_text(const NS::Error* error) {
    return error == nullptr ? "Metal gave no reason" : error->localizedDescription()->utf8String();
}

// Takes ownership of an object Metal just made for the caller. Throws std::runtime_error for null.
template <typename T>
[[nodiscard]] Ref<T> own(T* object, std::string_view what, const NS::Error* error = nullptr) {
    if (object == nullptr) {
        throw std::runtime_error("Metal: no " + std::string(what) + ": " + error_text(error));
    }
    return NS::TransferPtr(object);
}

template <typename Descriptor> [[nodiscard]] Ref<Descriptor> make_descriptor() {
    return NS::TransferPtr(Descriptor::alloc()->init());
}

// For an operation of the RHI that a later task of 0048 brings.
[[noreturn]] inline void not_implemented(std::string_view operation, std::string_view task) {
    throw std::runtime_error(
        std::string(operation) +
        ": the Metal backend does not implement this yet (0048:" + std::string(task) + ")");
}

} // namespace aurore::rhi
