#!/bin/bash
# Configure, build and test Aurore on macOS (0047:T004); scripts/dev.ps1 is the Windows entry point.
#
#   scripts/dev.sh configure [--fresh]                    cmake --preset macos-debug
#   scripts/dev.sh build     [--target <target>]
#   scripts/dev.sh test      [--label <module>] [--filter <regex>]
#
# Every command takes --preset <macos-debug or macos-release>; the default is macos-debug.
# The tools and their paths come from scripts/bootstrap_mac.sh. Setup: docs/setup/macos.md.
# Works with the bash 3.2 of macOS.
set -euo pipefail

usage() { sed -n '2,10s/^# \{0,1\}//p' "$0" >&2; exit 2; }

command=${1:-}
case "$command" in
    configure | build | test) shift ;;
    *) usage ;;
esac
preset=macos-debug
arguments=()
while [ $# -gt 0 ]; do
    case "$command $1" in
        "configure --fresh") arguments+=(--fresh); shift; continue ;;
        *" --preset" | "build --target" | "test --label" | "test --filter") ;;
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
environment=$(scripts/bootstrap_mac.sh env)
eval "$environment"
# The Mac build must not depend on an installed Vulkan SDK.
unset VULKAN_SDK

# bash 3.2 rejects an empty array under `set -u`, hence the ${arguments[@]+...} form.
case "$command" in
    configure) cmake --preset "$preset" ${arguments[@]+"${arguments[@]}"} ;;
    build) cmake --build --preset "$preset" ${arguments[@]+"${arguments[@]}"} ;;
    test) ctest --preset "$preset" --output-on-failure -j "$(sysctl -n hw.ncpu)" ${arguments[@]+"${arguments[@]}"} ;;
esac
