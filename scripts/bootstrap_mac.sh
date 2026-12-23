#!/bin/bash
# The Apple Silicon toolchain of Aurore: install the pinned tools, check them, prove them (0047:T003).
#
#   scripts/bootstrap_mac.sh install         fetch the pinned vcpkg checkout and Slang release
#   scripts/bootstrap_mac.sh install-llvm    fetch the pinned clang-format and clang-tidy (1.5 GB download),
#                                            which only scripts/dev.sh format and tidy need
#   scripts/bootstrap_mac.sh check           report every tool with its version, architecture and digest
#   scripts/bootstrap_mac.sh probe           check, then build and run tools/mac_probe and compile
#                                            shaders to Metal libraries, reusing built dependencies
#   scripts/bootstrap_mac.sh probe --clean   the same, building every dependency from source
#   scripts/bootstrap_mac.sh env             check what an engine build needs and print its environment
#                                            as export commands (scripts/dev.sh evaluates them)
#   scripts/bootstrap_mac.sh llvm            check clang-format and clang-tidy and print their directory
#
# Never needs sudo and installs nothing outside AURORE_TOOLS_ROOT (default ~/Library/Caches/Aurore).
# Xcode, its Metal toolchain, CMake and Ninja are manual prerequisites: docs/setup/macos.md.
# Overrides: DEVELOPER_DIR, VCPKG_ROOT, AURORE_SLANGC, AURORE_LLVM_BIN, AURORE_TOOLS_ROOT.
# Works with the bash 3.2 of macOS.
set -euo pipefail

# The Windows build uses the slangc of the same release (docs/setup/toolchain.md).
slang_version=2026.13.1
slang_sha256=cf58b42ba87f66f58e0de297da57f4a5c92d00b7e7f38a708d2a4244abd8d003
slang_archive="slang-$slang_version-macos-aarch64.tar.gz"
slang_url="https://github.com/shader-slang/slang/releases/download/v$slang_version/$slang_archive"

# The release of .github/actions/setup-windows. The Windows minimum applies to another one
# (scripts/verify_environment.ps1).
llvm_version=22.1.8
llvm_minimum=20.1.8
llvm_sha256=f260f4f7c0d430828a81ae8a3826a1d63fc0963ec2459489308cc23b1f7eab4f
llvm_archive="LLVM-$llvm_version-macOS-ARM64.tar.xz"
llvm_url="https://github.com/llvm/llvm-project/releases/download/llvmorg-$llvm_version/$llvm_archive"

repo=$(cd "$(dirname "$0")/.." && pwd)
vcpkg_commit=$(sed -n 's/.*"builtin-baseline": *"\([0-9a-f]\{40\}\)".*/\1/p' "$repo/vcpkg.json")
tools_root=${AURORE_TOOLS_ROOT:-$HOME/Library/Caches/Aurore}
vcpkg_root=${VCPKG_ROOT:-$tools_root/vcpkg}
slangc=${AURORE_SLANGC:-$tools_root/slang-$slang_version/bin/slangc}
llvm_bin=${AURORE_LLVM_BIN:-$tools_root/llvm-$llvm_version/bin}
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

# Both tools of one LLVM, as on Windows: another version formats and reports differently.
check_llvm() {
    local tool version versions=
    for tool in clang-format clang-tidy; do
        check_tool "$tool" "$llvm_bin/$tool" "$llvm_minimum" --version
        version=$("$llvm_bin/$tool" --version 2>/dev/null | grep -oE '[0-9]+\.[0-9]+\.[0-9]+' | head -1 || true)
        versions="$versions $version"
    done
    # shellcheck disable=SC2086
    set -- $versions
    [ "${1:-}" = "${2:-}" ] || fail LLVM "clang-format ${1:-?} and clang-tidy ${2:-?} differ in $llvm_bin."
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
    if [ -n "${AURORE_LLVM_BIN:-}" ] || [ -d "$llvm_bin" ]; then
        check_llvm
    else
        printf '[WARN] %-16s %s\n' LLVM "no $llvm_bin: dev.sh format and tidy need it. Run: scripts/bootstrap_mac.sh install-llvm"
    fi
    finish_check
}

# Only the directory goes to stdout.
print_llvm() {
    [ -d "$llvm_bin" ] || die "clang-format and clang-tidy not found at $llvm_bin. Run: scripts/bootstrap_mac.sh install-llvm"
    check_llvm >/dev/null
    finish_check
    echo "$llvm_bin"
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
        curl --fail --silent --show-error --location --retry 5 --retry-all-errors --output "$archive.part" "$slang_url"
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

# The archive holds a whole toolchain: only the two programs and the compiler's own headers stay.
install_llvm() {
    local directory="$tools_root/llvm-$llvm_version" archive="$tools_root/downloads/$llvm_archive"
    if [ ! -x "$directory/bin/clang-tidy" ]; then
        mkdir -p "$tools_root/downloads"
        if [ ! -f "$archive" ]; then
            curl --fail --silent --show-error --location --retry 5 --retry-all-errors --output "$archive.part" "$llvm_url"
            mv "$archive.part" "$archive"
        fi
        [ "$(digest "$archive")" = "$llvm_sha256" ] ||
            die "$archive does not have the pinned SHA-256 $llvm_sha256. Delete it and run install-llvm again."
        rm -rf "$directory.part"
        mkdir -p "$directory.part"
        tar -xJf "$archive" -C "$directory.part" --strip-components 1 \
            '*/bin/clang-format' '*/bin/clang-tidy' "*/lib/clang/${llvm_version%%.*}/include"
        mv "$directory.part" "$directory"
        rm "$archive"
    fi
    echo "Installed clang-format and clang-tidy $llvm_version in $directory."
}

# Every second, the total memory of the build's processes, to stdout.
sample_memory() {
    while :; do
        ps -axo rss=,comm= | awk '/clang|\/ld|ninja|cmake|vcpkg/ { total += $1 } END { print total + 0 }'
        sleep 1
    done
}

# One shader per stage and those of aurore_metal_probe: Slang to Metal source, then Apple's compiler to
# a library, with the options of cmake/AuroreShaders.cmake, which compiles every permutation.
probe_shaders() {
    local out=$1 name library
    mkdir -p "$out"
    for name in triangle.vert post_process.frag light_culling.comp environment_cube_downsample.comp \
        shadow_alpha.vert shadow_alpha.frag; do
        "$slangc" "$repo/shaders/$name.slang" -target metal -DAURORE_METAL -warnings-disable 40100 \
            -entry main -matrix-layout-row-major \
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
    install-llvm) require_native_host; install_llvm ;;
    llvm) require_native_host; print_llvm ;;
    check) require_native_host; select_xcode; check ;;
    env) require_native_host; select_xcode; print_environment ;;
    probe) require_native_host; select_xcode; probe 0 ;;
    "probe --clean") require_native_host; select_xcode; probe 1 ;;
    *) sed -n '2,20s/^# \{0,1\}//p' "$0" >&2; exit 2 ;;
esac
