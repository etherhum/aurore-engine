// Metal 4's conventions, measured on the machine it runs on (0048:T004). The argument is the
// directory of the libraries that `scripts/bootstrap_mac.sh probe` compiles:
//
//   MTL_DEBUG_LAYER=1 MTL_SHADER_VALIDATION=1 MTL_SHADER_VALIDATION_REPORT_TO_STDERR=1 \
//       build/mac-probe/aurore_metal_probe build/mac-probe/shaders
//
// MEASURED lines are the same on each run, INFO lines are not. Exits 1 when a result cannot carry
// the backend (ADR-0051), 2 without a device that has Metal 4.

#include <cstdio>
#include <exception>

#include "metal_probe.hpp"

namespace {

// False when the machine cannot run the rest.
bool report_device() {
    const auto device = NS::TransferPtr(MTL::CreateSystemDefaultDevice());
    if (!device) {
        probe::info("no Metal device");
        return false;
    }
    std::string families;
    for (int family = 1; family <= 11; ++family) {
        const auto apple = static_cast<MTL::GPUFamily>(MTL::GPUFamilyApple1 + family - 1);
        if (device->supportsFamily(apple)) {
            families = std::format("Apple{}", family);
        }
    }
    const bool metal4 = device->supportsFamily(MTL::GPUFamilyMetal4);
    const auto* const os = NS::ProcessInfo::processInfo()->operatingSystemVersionString();
    probe::info("device {} ({}), family {}, Metal 4 {}, macOS {}, SDK {}",
                device->name()->utf8String(), device->architecture()->name()->utf8String(),
                families, metal4 ? "yes" : "no", os->utf8String(), __MAC_OS_X_VERSION_MAX_ALLOWED);
    probe::info(
        "unified memory {}, working set {} MB, largest buffer {} MB, argument buffers tier {}",
        device->hasUnifiedMemory(), device->recommendedMaxWorkingSetSize() >> 20U,
        device->maxBufferLength() >> 20U, static_cast<int>(device->argumentBuffersSupport()) + 1);
    return metal4;
}

} // namespace

int main(int argc, char** argv) {
    const auto pool = NS::TransferPtr(NS::AutoreleasePool::alloc()->init());
    if (argc != 2) {
        std::fprintf(stderr, "usage: %s <directory of metallib files>\n", argv[0]);
        return 1;
    }
    try {
        if (!report_device()) {
            std::puts("SKIP the measurements need a Metal 4 device");
            return 2;
        }
        probe::Gpu gpu(argv[1]);
        probe::clip_space(gpu);
        std::puts("PASS clip space");
        probe::bindings(gpu);
        std::puts("PASS bindings");
        probe::placement_heaps(gpu);
        std::puts("PASS placement heaps");
        probe::timestamps(gpu);
        std::puts("PASS timestamps");
        return 0;
    } catch (const std::exception& error) {
        std::fprintf(stderr, "FAIL %s\n", error.what());
        return 1;
    }
}
