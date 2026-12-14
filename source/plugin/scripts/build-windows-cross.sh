#!/usr/bin/env bash
# Cross-compile Windows x64 VST3 with clang-cl + xwin MSVC CRT/SDK.
# JUCE 8 does not support MinGW; do not use a MinGW toolchain.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
JUCE_DIR="${1:-${JUCE_DIR:-/workspace/JUCE}}"
BUILD="$ROOT/cmake-win"
TOOLCHAIN="$ROOT/cmake/clang-cl-x86_64.cmake"
if [[ ! -f "$TOOLCHAIN" ]]; then
  echo "Missing $TOOLCHAIN" >&2
  exit 1
fi
# Host juceaide needs system freetype headers when JUCE bootstraps the tool.
export CPATH="${CPATH:-/usr/include/freetype2}"
cmake -S "$ROOT" -B "$BUILD" -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DJUCE_DIR="$JUCE_DIR" \
  -DCMAKE_TOOLCHAIN_FILE="$TOOLCHAIN" \
  -DFMRADIO_USE_FFMPEG=ON \
  -DFMRADIO_FFMPEG_WIN_PREFIX="${FFMPEG_WIN_PREFIX:-/workspace/deps/ffmpeg-win}"
cmake --build "$BUILD" --config Release -j"$(nproc)"
echo "Windows VST3: $BUILD/FMRadio_artefacts/Release/VST3/Radio Huba (Glinki Audio).vst3"
