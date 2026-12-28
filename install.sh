#!/bin/bash
# Installs (or updates) BLD and BLD FX on this Mac: VST3 and AU, with no Apple warning.
# Usage:  curl -fsSL https://raw.githubusercontent.com/armyzennbeats-sys/bld/main/install.sh | bash
set -e
VST3="$HOME/Library/Audio/Plug-Ins/VST3"
AU="$HOME/Library/Audio/Plug-Ins/Components"
mkdir -p "$VST3" "$AU"
TMP="$(mktemp -d)"; trap 'rm -rf "$TMP"' EXIT
echo "Downloading BLD..."
curl -fsSL -o "$TMP/BLD.zip" "https://github.com/armyzennbeats-sys/bld/releases/latest/download/BLD-macOS.zip"
ditto -x -k "$TMP/BLD.zip" "$TMP/x"
for n in "BLD" "BLD FX"; do
  rm -rf "$VST3/$n.vst3" "$AU/$n.component"
  cp -R "$TMP/x/BLD/$n.vst3" "$VST3/"
  cp -R "$TMP/x/BLD/$n.component" "$AU/"
  xattr -cr "$VST3/$n.vst3" "$AU/$n.component"
done
killall -9 AudioComponentRegistrar 2>/dev/null || true
echo "BLD and BLD FX installed in ~/Library/Audio/Plug-Ins."
echo "Restart your DAW (FL Studio: Options > Manage plugins > Find more plugins)."
