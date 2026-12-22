#!/bin/bash
# Rejection cases of scripts/bootstrap_mac.sh, tools/mac_probe and scripts/dev.sh (0047:T003 and
# T004, T015): missing tools, wrong versions, wrong architectures, damaged downloads, wrong options.
# Needs a passing `bootstrap_mac.sh check`. No network and no dependency build. Everything it
# writes is in one temporary directory.
set -euo pipefail

repo=$(cd "$(dirname "$0")/.." && pwd)
script="$repo/scripts/bootstrap_mac.sh"
work=$(mktemp -d "${TMPDIR:-/tmp}/aurore-bootstrap.XXXXXX")
trap 'rm -rf "$work"' EXIT
passed=0
failed=0

# expect_failure <name> <expected text> <command...>: exits nonzero and says why.
expect_failure() {
    local name=$1 text=$2 output status=0
    shift 2
    output=$("$@" 2>&1) || status=$?
    if [ "$status" -ne 0 ] && printf '%s' "$output" | tr -s ' \n' ' ' | grep -qF -- "$text"; then
        echo "PASS $name"
        passed=$((passed + 1))
    else
        printf 'FAIL %s (exit %s, expected "%s")\n%s\n' "$name" "$status" "$text" "$output" >&2
        failed=$((failed + 1))
    fi
}

# fake <path> <arch> <version>: a real Mach-O program that prints a version.
fake() {
    mkdir -p "$(dirname "$1")"
    printf '#include <stdio.h>\nint main(void) { puts("%s"); return 0; }\n' "$3" |
        xcrun --sdk macosx clang -arch "$2" -x c - -o "$1"
}

# A PATH with only the named Homebrew tools beside the system ones.
path_with() {
    local directory="$work/path-$1" tool
    shift
    mkdir -p "$directory"
    for tool in "$@"; do ln -sf "$(command -v "$tool")" "$directory/$tool"; done
    echo "$directory:/usr/bin:/bin:/usr/sbin:/sbin"
}

[ -n "${DEVELOPER_DIR:-}" ] || export DEVELOPER_DIR=/Applications/Xcode.app/Contents/Developer
"$script" check >/dev/null || { echo "error: the toolchain must pass its check first." >&2; exit 1; }

without_ninja=$(path_with ninja cmake)
without_cmake=$(path_with cmake ninja)
expect_failure "missing Ninja" "Ninja not found" env PATH="$without_ninja" "$script" check
expect_failure "missing CMake" "CMake not found" env PATH="$without_cmake" "$script" check
expect_failure "missing slangc" "slangc not found at $work/none" env AURORE_SLANGC="$work/none" "$script" check
expect_failure "missing vcpkg" "no bootstrapped checkout" env VCPKG_ROOT="$work/none" "$script" check
expect_failure "Command Line Tools without Xcode" "no usable Xcode" \
    env DEVELOPER_DIR=/Library/Developer/CommandLineTools "$script" check

# An Xcode without its Metal component: xcrun works, except for metal.
mkdir -p "$work/no-metal"
cat >"$work/no-metal/xcrun" <<'EOF'
#!/bin/bash
case " $* " in *" metal "*) exit 72 ;; esac
exec /usr/bin/xcrun "$@"
EOF
chmod +x "$work/no-metal/xcrun"
expect_failure "missing Metal toolchain" "xcodebuild -downloadComponent MetalToolchain" \
    env PATH="$work/no-metal:$PATH" "$script" env

dev="$repo/scripts/dev.sh"
expect_failure "dev.sh without Ninja" "Ninja not found" env PATH="$without_ninja" "$dev" build
expect_failure "dev.sh without vcpkg" "no bootstrapped checkout" env VCPKG_ROOT="$work/none" "$dev" configure
expect_failure "dev.sh with another command's option" "build does not take --label" "$dev" build --label core
expect_failure "dev.sh option without a value" "--preset needs a value" "$dev" test --preset
expect_failure "dev.sh with a Windows preset" "msvc-debug is not a macOS preset" "$dev" configure --preset msvc-debug
expect_failure "dev.sh format with a preset" "format does not take --preset" "$dev" format --preset macos-debug
expect_failure "dev.sh without slangc" "slangc not found" env AURORE_SLANGC="$work/none" "$dev" configure

fake "$work/old/slangc" arm64 2025.1.0
expect_failure "slangc of another release" "2025.1.0 is not the pinned" \
    env AURORE_SLANGC="$work/old/slangc" "$script" check
fake "$work/intel/slangc" x86_64 2026.13.1
expect_failure "x86_64 slangc" "is not a native arm64 binary (x86_64)" \
    env AURORE_SLANGC="$work/intel/slangc" "$script" check
fake "$work/old/ninja" arm64 1.10.2
expect_failure "Ninja below the minimum" "1.10.2 is below the required 1.11" \
    env PATH="$work/old:$PATH" "$script" check

expect_failure "dev.sh tidy without LLVM" "Run: scripts/bootstrap_mac.sh install-llvm" \
    env AURORE_LLVM_BIN="$work/none" "$dev" tidy
fake "$work/llvm-old/clang-format" arm64 20.1.5
fake "$work/llvm-old/clang-tidy" arm64 20.1.5
expect_failure "LLVM below the minimum" "20.1.5 is below the required 20.1.8" \
    env AURORE_LLVM_BIN="$work/llvm-old" "$script" check
fake "$work/llvm-mixed/clang-format" arm64 22.1.8
fake "$work/llvm-mixed/clang-tidy" arm64 21.1.0
expect_failure "two LLVM versions" "clang-format 22.1.8 and clang-tidy 21.1.0 differ" \
    env AURORE_LLVM_BIN="$work/llvm-mixed" "$script" check

mkdir -p "$work/vcpkg"
git -C "$work/vcpkg" init --quiet
git -C "$work/vcpkg" -c user.name=test -c user.email=test@localhost -c commit.gpgsign=false \
    commit --quiet --allow-empty -m other
fake "$work/vcpkg/vcpkg" arm64 1.0.0
expect_failure "vcpkg at another commit" "not the pinned" env VCPKG_ROOT="$work/vcpkg" "$script" check

# The checkout stands in for a finished clone, so install reaches the Slang archive offline.
commit=$(sed -n 's/.*"builtin-baseline": *"\([0-9a-f]*\)".*/\1/p' "$repo/vcpkg.json")
tools="$work/tools"
mkdir -p "$tools/downloads"
cat >"$work/git" <<EOF
#!/bin/bash
echo $commit
EOF
chmod +x "$work/git"
mkdir -p "$tools/vcpkg"
fake "$tools/vcpkg/vcpkg" arm64 1.0.0
echo damaged >"$tools/downloads/slang-2026.13.1-macos-aarch64.tar.gz"
expect_failure "damaged Slang archive" "does not have the pinned SHA-256" \
    env PATH="$work:$PATH" AURORE_TOOLS_ROOT="$tools" "$script" install
echo damaged >"$tools/downloads/LLVM-22.1.8-macOS-ARM64.tar.xz"
expect_failure "damaged LLVM archive" "does not have the pinned SHA-256" \
    env AURORE_TOOLS_ROOT="$tools" "$script" install-llvm
if [ -e "$tools/slang-2026.13.1" ] || [ -e "$tools/llvm-22.1.8" ]; then
    echo "FAIL a damaged archive was extracted" >&2
    failed=$((failed + 1))
fi

expect_failure "x86_64 shell" "a native arm64 shell is required" \
    env PATH="$work/rosetta:$PATH" bash -c 'mkdir -p "$1" && printf "#!/bin/bash\n[ \"\$1\" = -m ] && echo x86_64 || echo Darwin\n" >"$1/uname" && chmod +x "$1/uname" && "$2" check' _ "$work/rosetta" "$script"

# The probe project refuses a wrong target before vcpkg installs anything.
configure() {
    cmake -S "$repo/tools/mac_probe" -B "$work/build-$1" -G Ninja -DVCPKG_HOST_TRIPLET=arm64-osx "${@:2}"
}
expect_failure "x86_64 architecture" "builds arm64 only, not 'x86_64'" \
    configure arch -DVCPKG_TARGET_TRIPLET=arm64-osx -DCMAKE_OSX_ARCHITECTURES=x86_64
expect_failure "universal architecture" "builds arm64 only" \
    configure universal -DVCPKG_TARGET_TRIPLET=arm64-osx '-DCMAKE_OSX_ARCHITECTURES=arm64;x86_64'
expect_failure "x64-osx triplet" "needs the arm64-osx target and host triplets" \
    configure triplet -DVCPKG_TARGET_TRIPLET=x64-osx -DCMAKE_OSX_ARCHITECTURES=arm64

echo "$passed passed, $failed failed."
[ "$failed" -eq 0 ]
