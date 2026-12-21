#!/usr/bin/env bash
# VOCYRA - macOS build (Universal Binary: Apple Silicon + Intel)
#
#   ./scripts/build_macos.sh              build Release (AU, VST3, Standalone)
#   ./scripts/build_macos.sh --install    + ad-hoc sign, copy to ~/Library/Audio/Plug-Ins, run auval
#   ./scripts/build_macos.sh --native     build only for this Mac's CPU (faster while developing)
#   ./scripts/build_macos.sh --debug      Debug configuration
#
# Requirements: Xcode 14+ (with command line tools), CMake >= 3.22 (brew install cmake), git.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
BUILD="$ROOT/build-mac"
CONFIG=Release
INSTALL=0
ARCHS="arm64;x86_64"

for a in "$@"; do
  case "$a" in
    --install) INSTALL=1 ;;
    --native)  ARCHS="$(uname -m)" ;;
    --debug)   CONFIG=Debug ;;
    *) echo "unknown option: $a"; exit 1 ;;
  esac
done

command -v xcodebuild >/dev/null || { echo "Xcode is required (App Store), then: xcode-select --install"; exit 1; }
command -v cmake      >/dev/null || { echo "CMake is required: brew install cmake"; exit 1; }

echo "==> Configure ($CONFIG, archs: $ARCHS)"
cmake -S "$ROOT" -B "$BUILD" -G Xcode \
      -DCMAKE_OSX_ARCHITECTURES="$ARCHS" \
      -DCMAKE_OSX_DEPLOYMENT_TARGET=11.0 \
      ${JUCE_PATH:+-DJUCE_PATH="$JUCE_PATH"}

echo "==> Build"
cmake --build "$BUILD" --config "$CONFIG" --parallel "$(sysctl -n hw.ncpu)"

ART="$BUILD/Vocyra_artefacts/$CONFIG"
AU="$ART/AU/VOCYRA.component"
VST3="$ART/VST3/VOCYRA.vst3"
APP="$ART/Standalone/VOCYRA.app"

echo "==> Artefacts"
for b in "$AU" "$VST3" "$APP"; do
  [ -d "$b" ] || { echo "missing: $b"; exit 1; }
  bin="$(find "$b/Contents/MacOS" -type f -maxdepth 1 | head -1)"
  printf "  %-60s %s\n" "$(basename "$b")" "$(lipo -archs "$bin")"
done

if [ "$INSTALL" = 1 ]; then
  echo "==> Ad-hoc signing (local testing only - use sign_notarize_macos.sh for distribution)"
  for b in "$AU" "$VST3" "$APP"; do codesign --force --deep --sign - "$b"; done

  echo "==> Install to ~/Library/Audio/Plug-Ins"
  mkdir -p ~/Library/Audio/Plug-Ins/Components ~/Library/Audio/Plug-Ins/VST3
  rm -rf ~/Library/Audio/Plug-Ins/Components/VOCYRA.component ~/Library/Audio/Plug-Ins/VST3/VOCYRA.vst3
  cp -R "$AU"   ~/Library/Audio/Plug-Ins/Components/
  cp -R "$VST3" ~/Library/Audio/Plug-Ins/VST3/

  echo "==> AU validation (type aumf, subtype Vcy1, manufacturer Vcyr)"
  killall -9 AudioComponentRegistrar 2>/dev/null || true
  sleep 2
  auval -v aumf Vcy1 Vcyr && echo "auval: PASSED" || { echo "auval: FAILED (see output above)"; exit 1; }
fi

echo "==> Done: $ART"
