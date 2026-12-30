#!/bin/bash
# Groove EQ. Copyright (C) 2026 Funky New Media
# SPDX-License-Identifier: AGPL-3.0-only
# Free software, with no warranty: see LICENSE.
# Makes this system's download in dist/, from what is already built in build/: on a Mac the installer (.pkg) and a zip, on Linux a zip.
# On a Mac, NOTARY=<notarytool keychain profile> also signs with the Developer ID certificates in the keychain and has Apple notarize
# both downloads. Without it they are signed ad hoc, for testing only. OUT=<folder> packages plugins from somewhere else than build/.
# Windows has its own: packaging/windows.iss. GitHub makes all three: .github/workflows/build.yml
set -e
cd "$(dirname "$0")/.."
V=$(sed -n 's/^project(GrooveEQ VERSION \([0-9.]*\).*/\1/p' CMakeLists.txt); OUT="${OUT:-$PWD/build/GrooveEQ_artefacts/Release}"
mkdir -p dist; W=$(mktemp -d); trap 'rm -rf "$W"' EXIT
if [ "$(uname)" = Darwin ]; then
  P="$W/root/Library/Audio/Plug-Ins"; mkdir -p "$P/Components" "$P/VST3" "$W/res"
  export COPYFILE_DISABLE=1
  ditto --norsrc --noextattr "$OUT/AU/Groove EQ.component" "$P/Components/Groove EQ.component"
  ditto --norsrc --noextattr "$OUT/VST3/Groove EQ.vst3" "$P/VST3/Groove EQ.vst3"
  A=(--sign -); I=()
  if [ -n "$NOTARY" ]; then
    id() { security find-identity -v | sed -n "s/^ *[0-9]*) \([0-9A-F]*\) \"Developer ID $1: .*/\1/p" | head -1; }
    A=(--sign "$(id Application)" --options runtime --timestamp); I=(--sign "$(id Installer)" --timestamp)
    [ -n "${A[1]}" ] && [ -n "${I[1]}" ] || { echo "no Developer ID certificates in the keychain" >&2; exit 1; }
  fi
  apple() { xcrun notarytool submit "$1" --keychain-profile "$NOTARY" --wait --timeout 60m > "$W/notary.txt" 2>&1 || true; cat "$W/notary.txt" >&2; grep -q 'status: Accepted' "$W/notary.txt"; }
  for b in "$P/Components/Groove EQ.component" "$P/VST3/Groove EQ.vst3"; do codesign --force "${A[@]}" "$b"; codesign --verify --strict "$b"; done
  if [ -n "$NOTARY" ]; then
    ditto -c -k --keepParent "$W/root" "$W/both.zip"; apple "$W/both.zip"
    for b in "$P/Components/Groove EQ.component" "$P/VST3/Groove EQ.vst3"; do xcrun stapler staple "$b" >&2; done
  fi
  pkgbuild --analyze --root "$W/root" "$W/parts.plist" > /dev/null
  for i in 0 1; do plutil -replace "$i.BundleIsRelocatable" -bool NO "$W/parts.plist"; done   # or it would go looking for another copy, and put it there
  pkgbuild --root "$W/root" --component-plist "$W/parts.plist" --identifier com.funkynewmedia.grooveeq.pkg --version "$V" --ownership recommended "$W/GrooveEQ.pkg" > /dev/null
  for f in welcome done; do sed "s/@VERSION@/$V/" "packaging/mac-$f.txt" > "$W/res/$f.txt"; done; cp LICENSE "$W/res/LICENSE.txt"
  cat > "$W/dist.xml" <<X
<?xml version="1.0" encoding="utf-8"?>
<installer-gui-script minSpecVersion="2">
  <title>Groove EQ $V</title>
  <welcome file="welcome.txt"/><license file="LICENSE.txt"/><conclusion file="done.txt"/>
  <options customize="never" require-scripts="false" hostArchitectures="arm64,x86_64"/>
  <domains enable_localSystem="true"/>
  <volume-check><allowed-os-versions><os-version min="11.0"/></allowed-os-versions></volume-check>
  <choices-outline><line choice="all"/></choices-outline>
  <choice id="all" title="Groove EQ"><pkg-ref id="com.funkynewmedia.grooveeq.pkg"/></choice>
  <pkg-ref id="com.funkynewmedia.grooveeq.pkg" version="$V">GrooveEQ.pkg</pkg-ref>
</installer-gui-script>
X
  F="dist/Groove-EQ-$V-macOS.pkg"; rm -f "$F"
  productbuild --distribution "$W/dist.xml" --resources "$W/res" --package-path "$W" ${I[@]+"${I[@]}"} "$F" > /dev/null
  if [ -n "$NOTARY" ]; then apple "$F"; xcrun stapler staple "$F" >&2; fi
  N="Groove-EQ-$V-macOS"; Z="$W/$N"; mkdir "$Z"   # and a zip, to copy by hand
  ditto "$P/Components/Groove EQ.component" "$Z/Groove EQ.component"; ditto "$P/VST3/Groove EQ.vst3" "$Z/Groove EQ.vst3"
  sed "s/@VERSION@/$V/" packaging/mac-read-me.txt > "$Z/READ ME FIRST.txt"; cp LICENSE "$Z/LICENSE.txt"; cp Fonts/OFL.txt "$Z/Chakra Petch (OFL).txt"
  rm -f "dist/$N.zip"; ditto -c -k --norsrc --noextattr --keepParent "$Z" "dist/$N.zip"
else
  N="Groove-EQ-$V-Linux-beta"; P="$W/$N"; F="dist/$N.zip"; mkdir -p "$P"; rm -f "$F"
  cp -r "$OUT/VST3/Groove EQ.vst3" "$P/"; strip --strip-unneeded "$P/Groove EQ.vst3/Contents/x86_64-linux/Groove EQ.so"
  sed "s/@VERSION@/$V/" packaging/linux-read-me.txt > "$P/READ ME FIRST.txt"; cp LICENSE "$P/LICENSE.txt"; cp Fonts/OFL.txt "$P/Chakra Petch (OFL).txt"
  (cd "$W" && zip -qrX "$OLDPWD/$F" "$N")
fi
echo "$F"
