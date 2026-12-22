#!/bin/bash
# Configure, build, test and check Aurore on macOS; scripts/dev.ps1 is the Windows entry point.
#
#   scripts/dev.sh configure [--fresh]                    cmake --preset macos-debug
#   scripts/dev.sh build     [--target <target>]
#   scripts/dev.sh test      [--label <module>] [--filter <regex>]
#   scripts/dev.sh format                                 the clang-format check
#   scripts/dev.sh tidy      [--all]                      configure and build macos-analysis, then clang-tidy
#                                                         on the files changed against main, or on all
#
# The first three take --preset <macos-debug, macos-release or macos-asan>; the default is macos-debug.
# The tools and their paths come from scripts/bootstrap_mac.sh. Setup: docs/setup/macos.md.
# Works with the bash 3.2 of macOS.
set -euo pipefail

usage() { sed -n '2,13s/^# \{0,1\}//p' "$0" >&2; exit 2; }

command=${1:-}
case "$command" in
    configure | build | test | format | tidy) shift ;;
    *) usage ;;
esac
preset=macos-debug
all=0
arguments=()
while [ $# -gt 0 ]; do
    case "$command $1" in
        "configure --fresh") arguments+=(--fresh); shift; continue ;;
        "tidy --all") all=1; shift; continue ;;
        "configure --preset" | "build --preset" | "test --preset" | "build --target" | "test --label" | "test --filter") ;;
        *) echo "error: $command does not take $1" >&2; usage ;;
    esac
    [ $# -ge 2 ] || { echo "error: $1 needs a value" >&2; usage; }
    case "$1" in
        --preset) preset=$2 ;;
        --target) arguments+=(--target "$2") ;;
        --label) arguments+=(-L "$2") ;;
        --filter) arguments+=(-R "$2") ;;
    esac
    shift 2
done

case "$preset" in
    macos-*) ;;
    *) echo "error: $preset is not a macOS preset" >&2; usage ;;
esac

cd "$(dirname "$0")/.."
if [ "$command" = format ] || [ "$command" = tidy ]; then
    llvm_bin=$(scripts/bootstrap_mac.sh llvm)
fi
if [ "$command" = format ]; then
    PATH="$llvm_bin:$PATH" exec pwsh -NoProfile -File scripts/verify_quality.ps1 -Check Format
fi
environment=$(scripts/bootstrap_mac.sh env)
eval "$environment"
# The Mac build must not depend on an installed Vulkan SDK.
unset VULKAN_SDK

if [ "$command" = tidy ]; then
    cmake --preset macos-analysis
    cmake --build --preset macos-analysis
    if [ "$all" = 0 ]; then
        changed=$(mktemp "${TMPDIR:-/tmp}/aurore-tidy.XXXXXX")
        trap 'rm -f "$changed"' EXIT
        # Uncommitted and new files too.
        { git diff --name-only "$(git merge-base HEAD origin/main)"; git ls-files --others --exclude-standard; } >"$changed"
        arguments=(-ChangedPathsFile "$changed")
    fi
    PATH="$llvm_bin:$PATH" pwsh -NoProfile -File scripts/verify_quality.ps1 -Check Tidy ${arguments[@]+"${arguments[@]}"}
    exit
fi

# bash 3.2 rejects an empty array under `set -u`, hence the ${arguments[@]+...} form.
case "$command" in
    configure) cmake --preset "$preset" ${arguments[@]+"${arguments[@]}"} ;;
    build) cmake --build --preset "$preset" ${arguments[@]+"${arguments[@]}"} ;;
    test) ctest --preset "$preset" --output-on-failure -j "$(sysctl -n hw.ncpu)" ${arguments[@]+"${arguments[@]}"} ;;
esac
