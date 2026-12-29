#!/bin/bash
# Groove EQ. Copyright (C) 2026 Funky New Media
# SPDX-License-Identifier: AGPL-3.0-only
# Makes the download: dist/Groove-EQ-<version>-macOS.zip, with both plugins, the licence and the source they were built from.
set -e
cd "$(dirname "$0")/.."
V=$(sed -n 's/^project(GrooveEQ VERSION \([0-9.]*\).*/\1/p' CMakeLists.txt)
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release > /dev/null
cmake --build build --target GrooveEQ_VST3 GrooveEQ_AU -j 8 > /dev/null
P="dist/Groove EQ $V"; SRC="dist/groove-eq-$V"; OUT="build/GrooveEQ_artefacts/Release"
rm -rf "$P" "$SRC" "dist/Groove-EQ-$V-macOS.zip"
mkdir -p "$P/Source" "$P/Licences" "$SRC"
ditto "$OUT/AU/Groove EQ.component" "$P/Groove EQ.component"
ditto "$OUT/VST3/Groove EQ.vst3" "$P/Groove EQ.vst3"
for b in "$P/Groove EQ.component" "$P/Groove EQ.vst3"; do codesign --force --sign - "$b"; codesign --verify --strict "$b"; done
sed "s/@VERSION@/$V/" tools/READ-ME-FIRST.txt > "$P/READ ME FIRST.txt"
cp LICENSE "$P/LICENSE.txt"; cp Fonts/OFL.txt "$P/Licences/Chakra Petch (OFL).txt"
cp -R .gitignore CMakeLists.txt LICENSE README.md build.sh Source Fonts tools "$SRC/"
find "$SRC" "$P" -name .DS_Store -delete
(cd dist && COPYFILE_DISABLE=1 zip -qrX "Groove EQ $V/Source/groove-eq-$V-source.zip" "groove-eq-$V")
ditto -c -k --norsrc --noextattr --keepParent "$P" "dist/Groove-EQ-$V-macOS.zip"
rm -rf "$SRC"
echo "dist/Groove-EQ-$V-macOS.zip"
