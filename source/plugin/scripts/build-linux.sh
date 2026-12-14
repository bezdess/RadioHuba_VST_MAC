#!/usr/bin/env bash
# Native Linux build: VST3 + Standalone + FMRadioHeadless (FFmpeg if present).
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
JUCE_DIR="${1:-${JUCE_DIR:-/workspace/JUCE}}"
BUILD="$ROOT/cmake-linux"
cmake -S "$ROOT" -B "$BUILD" -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DJUCE_DIR="$JUCE_DIR" \
  -DCMAKE_C_COMPILER="${CC:-/usr/bin/gcc}" \
  -DCMAKE_CXX_COMPILER="${CXX:-/usr/bin/g++}"
cmake --build "$BUILD" --config Release -j"$(nproc)"
echo "Linux artefacts: $BUILD/FMRadio_artefacts/Release"
