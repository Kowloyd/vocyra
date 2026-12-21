#!/usr/bin/env bash
# VOCYRA - sign, notarize and package for distribution (macOS).
#
# One-time setup:
#   1. Apple Developer Program membership, certificates "Developer ID Application" and
#      "Developer ID Installer" in your keychain.
#   2. Store notarization credentials:
#        xcrun notarytool store-credentials vocyra-notary --apple-id you@example.com --team-id TEAMID
#
# Usage:
#   DEV_ID_APP="Developer ID Application: Your Name (TEAMID)" \
#   DEV_ID_INSTALLER="Developer ID Installer: Your Name (TEAMID)" \
#   NOTARY_PROFILE=vocyra-notary \
#   ./scripts/sign_notarize_macos.sh
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
ART="$ROOT/build-mac/Vocyra_artefacts/Release"
OUT="$ROOT/dist"
VERSION="$(grep -m1 -E '^project\(VOCYRA VERSION' "$ROOT/CMakeLists.txt" | sed -E 's/.*VERSION ([0-9.]+).*/\1/')"
ENT="$ROOT/scripts/entitlements.plist"

: "${DEV_ID_APP:?set DEV_ID_APP}"
: "${DEV_ID_INSTALLER:?set DEV_ID_INSTALLER}"
: "${NOTARY_PROFILE:?set NOTARY_PROFILE}"

AU="$ART/AU/VOCYRA.component"; VST3="$ART/VST3/VOCYRA.vst3"; APP="$ART/Standalone/VOCYRA.app"
for b in "$AU" "$VST3" "$APP"; do [ -d "$b" ] || { echo "build first: $b missing"; exit 1; }; done

echo "==> Codesign (hardened runtime, secure timestamp)"
for b in "$AU" "$VST3" "$APP"; do
  codesign --force --deep --options runtime --timestamp --entitlements "$ENT" --sign "$DEV_ID_APP" "$b"
  codesign --verify --deep --strict --verbose=2 "$b"
done

echo "==> Build installer package"
rm -rf "$OUT"; mkdir -p "$OUT/pkgroot-au/Library/Audio/Plug-Ins/Components" \
                         "$OUT/pkgroot-vst3/Library/Audio/Plug-Ins/VST3" "$OUT/pkgroot-app/Applications"
cp -R "$AU"   "$OUT/pkgroot-au/Library/Audio/Plug-Ins/Components/"
cp -R "$VST3" "$OUT/pkgroot-vst3/Library/Audio/Plug-Ins/VST3/"
cp -R "$APP"  "$OUT/pkgroot-app/Applications/"
pkgbuild --root "$OUT/pkgroot-au"   --identifier com.vocyra.vocyra.au   --version "$VERSION" --install-location / "$OUT/au.pkg"
pkgbuild --root "$OUT/pkgroot-vst3" --identifier com.vocyra.vocyra.vst3 --version "$VERSION" --install-location / "$OUT/vst3.pkg"
pkgbuild --root "$OUT/pkgroot-app"  --identifier com.vocyra.vocyra.app  --version "$VERSION" --install-location / "$OUT/app.pkg"
productbuild --package "$OUT/au.pkg" --package "$OUT/vst3.pkg" --package "$OUT/app.pkg" \
             --sign "$DEV_ID_INSTALLER" "$OUT/VOCYRA-$VERSION-macOS.pkg"

echo "==> Notarize (this can take a few minutes)"
xcrun notarytool submit "$OUT/VOCYRA-$VERSION-macOS.pkg" --keychain-profile "$NOTARY_PROFILE" --wait
xcrun stapler staple "$OUT/VOCYRA-$VERSION-macOS.pkg"
spctl --assess --type install --verbose "$OUT/VOCYRA-$VERSION-macOS.pkg"

echo "==> Ready: $OUT/VOCYRA-$VERSION-macOS.pkg"
