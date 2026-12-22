#!/bin/bash
# The Apple Silicon toolchain of Aurore: install the pinned tools, check them, prove them (0047:T003).
#
#   scripts/bootstrap_mac.sh install         fetch the pinned vcpkg checkout and Slang release
#   scripts/bootstrap_mac.sh check           report every tool with its version, architecture and digest
#   scripts/bootstrap_mac.sh probe           check, then build and run tools/mac_probe and compile
#                                            shaders to Metal libraries, reusing built dependencies
#   scripts/bootstrap_mac.sh probe --clean   the same, building every dependency from source
#   scripts/bootstrap_mac.sh env             check what an engine build needs and print its environment
#                                            as export commands (scripts/dev.sh evaluates them)
#
# Never needs sudo and installs nothing outside AURORE_TOOLS_ROOT (default ~/Library/Caches/Aurore).
# Xcode, its Metal toolchain, CMake and Ninja are manual prerequisites: docs/setup/macos.md.
# Overrides: DEVELOPER_DIR, VCPKG_ROOT, AURORE_SLANGC, AURORE_TOOLS_ROOT.
# Works with the bash 3.2 of macOS.
set -euo pipefail

# The Windows build uses the slangc of the same release (docs/setup/toolchain.md).
slang_version=2026.13.1
slang_sha256=cf58b42ba87f66f58e0de297da57f4a5c92d00b7e7f38a708d2a4244abd8d003
slang_archive="slang-$slang_version-macos-aarch64.tar.gz"
slang_url="https://github.com/shader-slang/slang/releases/download/v$slang_version/$slang_archive"

repo=$(cd "$(dirname "$0")/.." && pwd)
vcpkg_commit=$(sed -n 's/.*"builtin-baseline": *"\([0-9a-f]\{40\}\)".*/\1/p' "$repo/vcpkg.json")
tools_root=${AURORE_TOOLS_ROOT:-$HOME/Library/Caches/Aurore}
vcpkg_root=${VCPKG_ROOT:-$tools_root/vcpkg}
slangc=${AURORE_SLANGC:-$tools_root/slang-$slang_version/bin/slangc}
failures=0

die() { echo "error: $*" >&2; exit 1; }
pass() { printf '[PASS] %-16s %s\n' "$1" "$2"; }
fail() { printf '[FAIL] %-16s %s\n' "$1" "$2" >&2; failures=$((failures + 1)); }
digest() { shasum -a 256 "$1" | cut -d ' ' -f 1; }

# True when version $1 is at least $2 (dotted numbers).
at_least() { [ "$(printf '%s\n%s\n' "$2" "$1" | sort -t . -k1,1n -k2,2n -k3,3n | head -1)" = "$2" ]; }

require_native_host() {
    [ "$(uname -s)" = Darwin ] || die "this script needs macOS."
    # uname reports x86_64 inside Rosetta, even on Apple Silicon.
    [ "$(uname -m)" = arm64 ] || die "a native arm64 shell is required, not $(uname -m) (Rosetta or an Intel Mac)."
}

# Selects a full Xcode without changing xcode-select, which needs sudo.
select_xcode() {
    if [ -z "${DEVELOPER_DIR:-}" ]; then
        DEVELOPER_DIR=$(xcode-select -p 2>/dev/null || true)
        if [ ! -x "$DEVELOPER_DIR/usr/bin/xcodebuild" ]; then
            DEVELOPER_DIR=/Applications/Xcode.app/Contents/Developer
        fi
    fi
    export DEVELOPER_DIR
}

# check_tool <name> <path> <minimum or =exact> <version arguments...>
check_tool() {
    local name=$1 path=$2 wanted=$3 archs version
    shift 3
    if [ -z "$path" ] || [ ! -x "$path" ]; then
        fail "$name" "not found${path:+ at $path}. See docs/setup/macos.md."
        return
    fi
    archs=$(lipo -archs "$path" 2>/dev/null || true)
    case " $archs " in
        *" arm64 "*) ;;
        *) fail "$name" "$path is not a native arm64 binary (${archs:-no Mach-O architecture})."; return ;;
    esac
    version=$("$path" "$@" 2>&1 | grep -oE '[0-9]+\.[0-9]+(\.[0-9]+)?' | head -1 || true)
    if [ -z "$version" ]; then
        fail "$name" "cannot read the version of $path."
    elif [ "${wanted#=}" != "$wanted" ] && [ "$version" != "${wanted#=}" ]; then
        fail "$name" "$version is not the pinned ${wanted#=} ($path)."
    elif ! at_least "$version" "${wanted#=}"; then
        fail "$name" "$version is below the required $wanted ($path)."
    else
        pass "$name" "$version ($path)"
    fi
}

check_xcode() {
    local xcode
    if ! xcode=$(xcodebuild -version 2>/dev/null); then
        fail Xcode "no usable Xcode at $DEVELOPER_DIR; the Command Line Tools have no Metal compiler. Install Xcode, open it once, or set DEVELOPER_DIR."
        return
    fi
    if ! xcodebuild -license check >/dev/null 2>&1; then
        fail Xcode "the license is not accepted. Run: sudo xcodebuild -license"
        return
    fi
    pass Xcode "$(echo "$xcode" | tr '\n' ' ')($DEVELOPER_DIR)"
    SDKROOT=$(xcrun --sdk macosx --show-sdk-path)
    # The real compilers, not the /usr/bin shims: vcpkg then rebuilds when the compiler changes.
    CC=$(xcrun --sdk macosx -f clang)
    CXX=$(xcrun --sdk macosx -f clang++)
    export SDKROOT CC CXX
    pass "macOS SDK" "$(xcrun --sdk macosx --show-sdk-version) ($SDKROOT)"
    pass AppleClang "$("$CXX" --version | head -1) ($CXX)"
}

check_metal() {
    local metal
    if metal=$(xcrun --sdk macosx metal --version 2>/dev/null); then
        pass Metal "$(echo "$metal" | head -1), sha256 $(digest "$(metal_binary)")"
    else
        fail Metal "the Metal toolchain is missing. Run: DEVELOPER_DIR=$DEVELOPER_DIR xcodebuild -downloadComponent MetalToolchain"
    fi
}

# xcrun finds a small launcher; the compiler lives in the downloaded component.
metal_binary() { echo "$(xcrun --sdk macosx metal --version | sed -n 's/^InstalledDir: //p')/metal"; }

check_vcpkg() {
    local head
    if [ ! -x "$vcpkg_root/vcpkg" ]; then
        fail vcpkg "no bootstrapped checkout at $vcpkg_root. Run: scripts/bootstrap_mac.sh install"
        return
    fi
    head=$(git -C "$vcpkg_root" rev-parse HEAD 2>/dev/null || true)
    if [ "$head" != "$vcpkg_commit" ]; then
        fail vcpkg "$vcpkg_root is at ${head:-no commit}, not the pinned $vcpkg_commit. Unset VCPKG_ROOT and run: scripts/bootstrap_mac.sh install"
        return
    fi
    pass vcpkg "$("$vcpkg_root/vcpkg" version | sed -n '1s/.*version //p') at $head ($vcpkg_root)"
}

# What configuring and building needs: slangc and the Metal compiler for the shader libraries.
check_build_tools() {
    check_xcode
    check_tool CMake "$(command -v cmake || true)" 3.28 --version
    check_tool Ninja "$(command -v ninja || true)" 1.11 --version
    check_vcpkg
    check_tool slangc "$slangc" "=$slang_version" -version
    [ -z "${SDKROOT:-}" ] || check_metal
}

finish_check() { [ "$failures" -eq 0 ] || die "$failures prerequisite(s) failed. See docs/setup/macos.md."; }

# Only the exports go to stdout.
print_environment() {
    check_build_tools >/dev/null
    finish_check
    mkdir -p "$tools_root/vcpkg-binary"
    printf 'export %s=%q\n' DEVELOPER_DIR "$DEVELOPER_DIR" SDKROOT "$SDKROOT" CC "$CC" CXX "$CXX" \
        VCPKG_ROOT "$vcpkg_root" AURORE_SLANGC "$slangc" \
        VCPKG_BINARY_SOURCES "${VCPKG_BINARY_SOURCES:-clear;files,$tools_root/vcpkg-binary,readwrite}"
}

check() {
    local build
    failures=0
    build=$(sw_vers -buildVersion)
    pass macOS "$(sw_vers -productVersion) ($build), $(sysctl -n machdep.cpu.brand_string), $(($(sysctl -n hw.memsize) / 1073741824)) GB"
    # Apple ends the build number of a beta with a lowercase letter.
    case "$build" in
        *[abcdefghijklmnopqrstuvwxyz]) printf '[WARN] %-16s %s\n' macOS "$build is a beta. ADR-0047 supports the current public release: record evidence there." ;;
    esac
    check_build_tools
    [ ! -f "$slangc" ] || pass "slangc digest" "sha256 $(digest "$slangc")"
    finish_check
}

install() {
    local slang_dir="$tools_root/slang-$slang_version" archive="$tools_root/downloads/$slang_archive" checkout="$tools_root/vcpkg"
    [ -n "$vcpkg_commit" ] || die "vcpkg.json has no builtin-baseline."
    mkdir -p "$tools_root/downloads"
    if [ ! -d "$checkout" ]; then
        # The registry reads versions from Git history: a shallow clone does not work.
        git clone --quiet https://github.com/microsoft/vcpkg.git "$checkout"
    fi
    if [ "$(git -C "$checkout" rev-parse HEAD)" != "$vcpkg_commit" ]; then
        git -C "$checkout" cat-file -e "$vcpkg_commit^{commit}" 2>/dev/null || git -C "$checkout" fetch --quiet origin
        git -C "$checkout" -c advice.detachedHead=false checkout --quiet "$vcpkg_commit"
        rm -f "$checkout/vcpkg"
    fi
    [ -x "$checkout/vcpkg" ] || "$checkout/bootstrap-vcpkg.sh" -disableMetrics
    if [ ! -f "$archive" ]; then
        curl --fail --silent --show-error --location --output "$archive.part" "$slang_url"
        mv "$archive.part" "$archive"
    fi
    [ "$(digest "$archive")" = "$slang_sha256" ] ||
        die "$archive does not have the pinned SHA-256 $slang_sha256. Delete it and run install again."
    if [ ! -x "$slang_dir/bin/slangc" ]; then
        mkdir -p "$slang_dir"
        tar -xzf "$archive" -C "$slang_dir"
    fi
    echo "Installed vcpkg $vcpkg_commit and Slang $slang_version in $tools_root."
}

# Every second, the total memory of the build's processes, to stdout.
sample_memory() {
    while :; do
        ps -axo rss=,comm= | awk '/clang|\/ld|ninja|cmake|vcpkg/ { total += $1 } END { print total + 0 }'
        sleep 1
    done
}

# One shader per stage: Slang to Metal source, then Apple's compiler to a library. The engine build
# compiles every permutation (cmake/AuroreShaders.cmake).
probe_shaders() {
    local out=$1 name library
    mkdir -p "$out"
    for name in triangle.vert post_process.frag light_culling.comp; do
        "$slangc" "$repo/shaders/$name.slang" -target metal -entry main -matrix-layout-row-major \
            -I "$repo/shaders" -o "$out/$name.metal"
        library="$out/$name.metallib"
        xcrun --sdk macosx metal "$out/$name.metal" -o "$library"
        [ "$(head -c 4 "$library")" = MTLB ] || die "$library is not a Metal library."
        echo "PASS $name.metallib"
    done
}

probe() {
    local clean=$1 build started sampler binary port unexpected=0
    check
    build="$repo/build/mac-probe"
    rm -rf "$build"
    mkdir -p "$build" "$tools_root/vcpkg-binary"
    # A clean run only writes the binary cache, so nothing prebuilt can hide a broken port.
    if [ "$clean" = 1 ]; then
        export VCPKG_BINARY_SOURCES="clear;files,$tools_root/vcpkg-binary,write"
    else
        export VCPKG_BINARY_SOURCES="clear;files,$tools_root/vcpkg-binary,readwrite"
    fi
    started=$(date +%s)
    sample_memory >"$build/memory.txt" &
    sampler=$!
    # Expanded now: the local variable is gone when the trap runs.
    # shellcheck disable=SC2064
    trap "kill $sampler 2>/dev/null || true" EXIT
    env -u VULKAN_SDK VCPKG_ROOT="$vcpkg_root" cmake -S "$repo/tools/mac_probe" -B "$build" -G Ninja \
        -DCMAKE_BUILD_TYPE=Debug \
        -DCMAKE_TOOLCHAIN_FILE="$vcpkg_root/scripts/buildsystems/vcpkg.cmake" \
        -DCMAKE_OSX_ARCHITECTURES=arm64 \
        -DVCPKG_MANIFEST_DIR="$repo" \
        -DVCPKG_TARGET_TRIPLET=arm64-osx -DVCPKG_HOST_TRIPLET=arm64-osx
    cmake --build "$build"
    binary="$build/aurore_mac_probe"
    "$binary"
    [ "$(lipo -archs "$binary")" = arm64 ] || die "$binary is not arm64 only."
    # A Windows or Vulkan port here means a missing platform qualifier in vcpkg.json.
    for port in gameinput vulkan vulkan-headers vulkan-loader vulkan-memory-allocator; do
        if [ -d "$build/vcpkg_installed/arm64-osx/share/$port" ]; then
            echo "FAIL $port was installed for macOS" >&2
            unexpected=1
        fi
    done
    [ "$unexpected" = 0 ] || die "platform-specific ports in the Mac closure."
    if otool -L "$binary" | grep -iE 'vulkan|moltenvk|/opt/homebrew|/usr/local'; then
        die "$binary depends on a library outside macOS and the pinned ports."
    fi
    probe_shaders "$build/shaders"
    kill "$sampler" 2>/dev/null || true
    echo "deployment target $(vtool -show-build "$binary" | awk '/minos/ { print $2 }')," \
        "$([ "$clean" = 1 ] && echo clean || echo cached) dependencies," \
        "$(($(date +%s) - started)) s, peak build memory $(($(sort -n "$build/memory.txt" | tail -1) / 1024)) MB"
    echo "Mac probe passed."
}

case "${1:-}${2:+ $2}" in
    install) require_native_host; install ;;
    check) require_native_host; select_xcode; check ;;
    env) require_native_host; select_xcode; print_environment ;;
    probe) require_native_host; select_xcode; probe 0 ;;
    "probe --clean") require_native_host; select_xcode; probe 1 ;;
    *) sed -n '2,17s/^# \{0,1\}//p' "$0" >&2; exit 2 ;;
esac
