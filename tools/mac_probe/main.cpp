// The Apple Silicon bootstrap probe (0047:T003). Prints one line per check; exits 1 on a failure.

#include <TargetConditionals.h>
#include <cstdio>
#include <exception>
#include <sys/sysctl.h>

#include "probe.hpp"

#if !TARGET_OS_OSX || !defined(__arm64__)
#error "The probe is a native arm64 macOS program."
#endif

int main() {
    try {
        int translated = 0;
        std::size_t size = sizeof(translated);
        // The key does not exist on a Mac without Rosetta: only a value of 1 means translated.
        static_cast<void>(::sysctlbyname("sysctl.proc_translated", &translated, &size, nullptr, 0));
        probe::require(translated == 0, "running under Rosetta");
        probe::language();
        std::puts("PASS C++23 library");
        probe::jobs();
        std::puts("PASS enkiTS");
        probe::physics();
        std::puts("PASS Jolt");
        probe::libraries();
        std::puts("PASS portable ports");
        return 0;
    } catch (const std::exception& error) {
        std::fprintf(stderr, "FAIL %s\n", error.what());
        return 1;
    }
}
