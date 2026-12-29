#!/bin/bash
# Groove EQ. Copyright (C) 2026 Funky New Media
# SPDX-License-Identifier: AGPL-3.0-only
# Free software, with no warranty: see LICENSE.
# Builds Groove EQ and installs it for this user: the AU (the one Audacity finds) and the VST3 (for other hosts).
set -e
cd "$(dirname "$0")"
[ -d JUCE ] || git clone -q --depth 1 --branch 9.0.7 https://github.com/juce-framework/JUCE.git JUCE
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --target GrooveEQ_VST3 GrooveEQ_AU -j 8
OUT="build/GrooveEQ_artefacts/Release"
install() {   # bundle, folder
  mkdir -p "$2"; rm -rf "$2/$(basename "$1")"; ditto "$1" "$2/$(basename "$1")"
  codesign --force --sign - "$2/$(basename "$1")"   # again: JUCE adds moduleinfo.json after signing, which breaks the seal
  codesign --verify --strict "$2/$(basename "$1")"
  echo "installed: $2/$(basename "$1")"
}
install "$OUT/VST3/Groove EQ.vst3" "$HOME/Library/Audio/Plug-Ins/VST3"
install "$OUT/AU/Groove EQ.component" "$HOME/Library/Audio/Plug-Ins/Components"
