#!/bin/bash
# Build Morello for Windows and make a folder with it and everything it needs, for the installer
# and as a portable program. Run it in the UCRT64 shell of MSYS2.
# Usage: scripts/msys2_prepare_standalone.sh
# The result is build/morello_VERSION_win64_portable, and a .7z file with it.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
BUILD="${ROOT}/build"
SYSTEM="/ucrt64"

echo "build..."
cmake -S "${ROOT}" -B "${BUILD}" -G Ninja -DCMAKE_BUILD_TYPE=Release -DUSE_NCNN=ON -DBUILD_TESTING=OFF
cmake --build "${BUILD}"

VERSION="$(sed -n 's/^#define PACKAGE_VERSION_WINDOWS_STR "\(.*\)"$/\1/p' "${BUILD}/generated/config.h")"
OUT="${BUILD}/morello_${VERSION}_win64_portable"
# the program finds its data from the name of this folder
OUT_SYSTEM="${OUT}/ucrt64"
OUT_BIN="${OUT_SYSTEM}/bin"
rm -rf "${OUT}" "${OUT}.7z"

echo "program and its data..."
cmake --install "${BUILD}" --prefix "$(cygpath -m "${OUT_SYSTEM}")" --strip > /dev/null
cp "${ROOT}/license.txt" "${OUT}/"
# made by scripts/get_dictionaries.sh
cp -r "${BUILD}/hunspell" "${OUT_SYSTEM}/share/morello/"

echo "Qt..."
windeployqt6 --release --no-translations --no-compiler-runtime --no-opengl-sw --no-system-d3d-compiler \
  "$(cygpath -m "${OUT_BIN}/morello.exe")"
# the platform of the exports and the checks, which open no window
cp "${SYSTEM}/share/qt6/plugins/platforms/qoffscreen.dll" "${OUT_BIN}/platforms/"
# the texts of the dialogs of Qt, beside the ones of Morello
cp "${SYSTEM}"/share/qt6/translations/qtbase_*.qm "${OUT_SYSTEM}/share/morello/translations/"

echo "LaTeX, for the formulas..."
cp "${SYSTEM}"/bin/{latex.exe,dvipng.exe,mktexfmt.exe,runscript.dll,runscript.tlu} "${OUT_BIN}/"
cp "${SYSTEM}/var/lib/texmf/web2c/pdftex/latex.fmt" "${SYSTEM}/var/lib/texmf/fonts/map/dvips/updmap/ps2pk.map" "${OUT_BIN}/"
cp -r "${SYSTEM}/share/texmf-dist" "${OUT_SYSTEM}/share/"

echo "libraries..."
# all the ones that these programs and modules need, and the ones that those need. The files are
# looked up where they came from: beside the copies there are only some of their libraries
while IFS= read -r library; do
  cp -n "${library}" "${OUT_BIN}/"
done < <({ ldd "${BUILD}/morello.exe" "${SYSTEM}"/bin/{latex.exe,dvipng.exe,mktexfmt.exe}
           find "${OUT_BIN}" -mindepth 2 -name '*.dll' -exec ldd {} +; } | awk '$3 ~ "^/ucrt64/bin/" {print $3}' | sort -u)
find "${OUT_BIN}" -name '*.dll' -exec strip --strip-unneeded {} + 2> /dev/null || true

test -f "${OUT_BIN}/platforms/qwindows.dll"
test -f "${OUT_SYSTEM}/share/morello/data/ocr_models/PP_OCRv6_tiny_rec.bin"
echo "7z..."
(cd "${BUILD}" && 7za a "${OUT}.7z" "$(basename "${OUT}")" > /dev/null)
du -sh "${OUT}" "${OUT}.7z"
