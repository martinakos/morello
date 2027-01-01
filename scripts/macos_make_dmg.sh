#!/bin/bash
# Make Morello.app, with Qt and all the libraries it needs inside, and a .dmg with it.
# Usage: scripts/macos_make_dmg.sh BUILD_DIR
# BUILD_DIR has the finished build. Qt and the other libraries come from Homebrew.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
BUILD="$(cd "$1" && pwd)"
BREW="$(brew --prefix)"
NAME="Morello"
VERSION="$(sed -n 's/^#define PACKAGE_VERSION "\(.*\)"$/\1/p' "${BUILD}/generated/config.h")"
ARCH="$(uname -m)"
OUT="${BUILD}/macos"
APP="${OUT}/dmg/${NAME}.app"
RES="${APP}/Contents/Resources"
EXE="${APP}/Contents/MacOS/morello"
DMG="${BUILD}/Morello-${VERSION}-macos-${ARCH}.dmg"

rm -rf "${OUT}" "${DMG}"
mkdir -p "${APP}/Contents/MacOS" "${RES}"

echo "program and its data..."
cmake --install "${BUILD}" --prefix "${OUT}/install" > /dev/null
cp "${BUILD}/morello" "${EXE}"
strip -x "${EXE}"
cp -R "${OUT}/install/share" "${RES}/share"
cp "${ROOT}/license.txt" "${RES}/"
# made by scripts/get_dictionaries.sh
cp -R "${BUILD}/hunspell" "${RES}/share/morello/"
# the texts of the dialogs of Qt, beside the ones of Morello
QT_TRANSLATIONS="$(qtpaths --query QT_INSTALL_TRANSLATIONS)"
cp -L "${QT_TRANSLATIONS}"/qtbase_*.qm "${RES}/share/morello/translations/"

echo "icon..."
ICONSET="${OUT}/morello.iconset"
mkdir -p "${ICONSET}"
for size in 16 32 128 256 512; do
  rsvg-convert -w ${size} -h ${size} "${ROOT}/icons/morello.svg" -o "${ICONSET}/icon_${size}x${size}.png"
  rsvg-convert -w $((size * 2)) -h $((size * 2)) "${ROOT}/icons/morello.svg" -o "${ICONSET}/icon_${size}x${size}@2x.png"
done
iconutil -c icns -o "${RES}/morello.icns" "${ICONSET}"

echo "description of the app..."
document_type() { # NAME EXTENSION
  # Alternate: Morello is offered for these documents, and the program that opens them stays the same
  cat << PLIST
    <dict>
      <key>CFBundleTypeName</key><string>$1</string>
      <key>CFBundleTypeRole</key><string>Editor</string>
      <key>CFBundleTypeExtensions</key><array><string>$2</string></array>
      <key>CFBundleTypeIconFile</key><string>morello</string>
      <key>LSHandlerRank</key><string>Alternate</string>
    </dict>
PLIST
}
write_plist() { # OLDEST_MACOS
cat > "${APP}/Contents/Info.plist" << PLIST
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
  <key>CFBundleName</key><string>${NAME}</string>
  <key>CFBundleDisplayName</key><string>${NAME}</string>
  <key>CFBundleIdentifier</key><string>io.github.martinakos.morello</string>
  <key>CFBundleExecutable</key><string>morello</string>
  <key>CFBundleIconFile</key><string>morello</string>
  <key>CFBundlePackageType</key><string>APPL</string>
  <key>CFBundleInfoDictionaryVersion</key><string>6.0</string>
  <key>CFBundleShortVersionString</key><string>${VERSION}</string>
  <key>CFBundleVersion</key><string>${VERSION%%-*}</string>
  <key>LSMinimumSystemVersion</key><string>$1</string>
  <key>NSHighResolutionCapable</key><true/>
  <key>NSPrincipalClass</key><string>NSApplication</string>
  <key>CFBundleDocumentTypes</key>
  <array>
$(document_type "Morello Document" ctbx)
$(document_type "CherryTree SQLite Document" ctb)
  </array>
</dict>
</plist>
PLIST
plutil -lint "${APP}/Contents/Info.plist"
}
write_plist 11.0

echo "Qt and the libraries..."
# Homebrew has the modules of Qt in several folders, and macdeployqt looks for the libraries in these
macdeployqt "${APP}" -verbose=1 -no-codesign -libpath="${BREW}/lib" -libpath="${BREW}/opt/libomp/lib" \
  > "${OUT}/macdeployqt.log" 2>&1 || { tail -30 "${OUT}/macdeployqt.log"; exit 1; }
# the platform of the exports and the checks, which open no window
PLUGINS="${APP}/Contents/PlugIns"
if [ ! -f "${PLUGINS}/platforms/libqoffscreen.dylib" ]; then
  cp -L "$(qtpaths --query QT_INSTALL_PLUGINS)/platforms/libqoffscreen.dylib" "${PLUGINS}/platforms/"
  chmod u+w "${PLUGINS}/platforms/libqoffscreen.dylib"
  macdeployqt "${APP}" -verbose=1 -no-codesign -executable="${PLUGINS}/platforms/libqoffscreen.dylib" \
    -libpath="${BREW}/lib" >> "${OUT}/macdeployqt.log" 2>&1
fi
test -f "${PLUGINS}/platforms/libqcocoa.dylib"
test -f "${PLUGINS}/iconengines/libqsvgicon.dylib"

MIN_MACOS="$(find "${APP}/Contents" -type f \( -name '*.dylib' -o -path '*.framework/Versions/*/Qt*' -o -name morello \) -exec vtool -show-build {} \; 2> /dev/null \
  | awk '$1 == "minos" {print $2}' | sort -t. -k1,1n -k2,2n | tail -1)"
write_plist "${MIN_MACOS}"

echo "signature..."
# without a certificate; the processors of Apple refuse a program without any signature
codesign --force --deep --sign - "${APP}"
codesign --verify --deep --strict "${APP}"

echo "dmg..."
ln -s /Applications "${OUT}/dmg/Applications"
hdiutil create -volname "${NAME}" -srcfolder "${OUT}/dmg" -format UDZO -ov "${DMG}" > /dev/null
echo "macOS ${MIN_MACOS} or later, ${ARCH}: $(du -h "${DMG}" | cut -f1) ${DMG}"
