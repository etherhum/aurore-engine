#!/bin/bash
# Prepares a GitHub-hosted Mac for scripts/dev.sh (0047:T004a). vcpkg, Slang and LLVM come from
# scripts/bootstrap_mac.sh, sccache and the Metal toolchain from here, and CMake, Ninja and PowerShell from the
# image. AURORE_TOOLS is build (no LLVM), analysis (everything) or format (LLVM only).
# To change the Xcode, change its version and build together: docs/setup/macos.md records it.
set -euo pipefail

xcode_version=27.3
xcode_build=27C47
# The version of .github/actions/setup-windows.
sccache_version=0.20.1
sccache_sha256=d2658c9a24bab25a24fdc1917cb5b614b7c20a4ce8f363e5303d37b7e699d5ec

die() { echo "::error::$*" >&2; exit 1; }
set_variable() { echo "$1=$2" | tee -a "$GITHUB_ENV"; }

# The image selects another Xcode by default.
DEVELOPER_DIR="/Applications/Xcode_$xcode_version.app/Contents/Developer"
export DEVELOPER_DIR
[ -d "$DEVELOPER_DIR" ] || die "the image has no Xcode $xcode_version: $(ls -d /Applications/Xcode*.app | tr '\n' ' ')"
actual_build=$(xcodebuild -version | sed -n 's/^Build version //p')
[ "$actual_build" = "$xcode_build" ] || die "Xcode $xcode_version has build $actual_build, not the recorded $xcode_build."

set_variable DEVELOPER_DIR "$DEVELOPER_DIR"
AURORE_TOOLS_ROOT="$RUNNER_TEMP/aurore-tools"
export AURORE_TOOLS_ROOT
set_variable AURORE_TOOLS_ROOT "$AURORE_TOOLS_ROOT"

case "${AURORE_TOOLS:-build}" in
    build) ;;
    analysis | format)
        started=$SECONDS
        scripts/bootstrap_mac.sh install-llvm
        echo "LLVM: $((SECONDS - started)) s"
        [ "$AURORE_TOOLS" = analysis ] || exit 0
        ;;
    *) die "unknown tools: $AURORE_TOOLS" ;;
esac

started=$SECONDS
scripts/bootstrap_mac.sh install
echo "vcpkg and Slang: $((SECONDS - started)) s"

# A component of the selected Xcode, about 840 MB. The image does not have it.
if ! xcrun --sdk macosx metal --version >/dev/null 2>&1; then
    started=$SECONDS
    for attempt in 1 2 3; do
        xcodebuild -downloadComponent MetalToolchain && break
        [ "$attempt" -lt 3 ] || die "the Metal toolchain cannot be downloaded."
        sleep 10
    done
    # The compiler can still be reported as missing just after a finished download
    # (run 51169413883). A minute later it is a real failure: the check below stops the job.
    for _ in $(seq 1 30); do
        xcrun --sdk macosx metal --version >/dev/null 2>&1 && break
        sleep 2
    done
    echo "Metal toolchain: $((SECONDS - started)) s"
fi
xcrun --sdk macosx metal --version | head -1

name="sccache-v$sccache_version-aarch64-apple-darwin"
archive="$RUNNER_TEMP/$name.tar.gz"
curl --fail --silent --show-error --location --retry 5 --retry-all-errors --output "$archive" \
    "https://github.com/mozilla/sccache/releases/download/v$sccache_version/$name.tar.gz"
actual=$(shasum -a 256 "$archive" | cut -d ' ' -f 1)
[ "$actual" = "$sccache_sha256" ] || die "sccache has SHA-256 $actual, not the pinned $sccache_sha256."
tar -xzf "$archive" -C "$AURORE_TOOLS_ROOT"
[ -x "$AURORE_TOOLS_ROOT/$name/sccache" ] || die "the sccache archive has no $name/sccache."
echo "$AURORE_TOOLS_ROOT/$name" >>"$GITHUB_PATH"

# The two directories the workflow restores and saves with actions/cache.
mkdir -p "$RUNNER_TEMP/aurore-vcpkg-binary"
set_variable VCPKG_BINARY_SOURCES "clear;files,$RUNNER_TEMP/aurore-vcpkg-binary,readwrite"
set_variable SCCACHE_DIR "$RUNNER_TEMP/aurore-sccache"
set_variable SCCACHE_CACHE_SIZE 1G
set_variable SCCACHE_IDLE_TIMEOUT 0
set_variable CMAKE_C_COMPILER_LAUNCHER sccache
set_variable CMAKE_CXX_COMPILER_LAUNCHER sccache
set_variable CMAKE_BUILD_PARALLEL_LEVEL "$(sysctl -n hw.ncpu)"
