#!/bin/bash
# Build Morello and make an AppImage of it, with its own Qt and with LaTeX for the formulas.
# Usage: scripts/create_appimage.sh [BUILD_DIR]        (the default is build-appimage)
# Run it on the oldest distribution where the AppImage must work: Ubuntu 22.04. Its Qt is too old,
# so this downloads the one of the Qt project, unless QT_DIR has the folder of another one.
# JOBS is the number of compilers that run at the same time.
set -euo pipefail

QT_VERSION="6.10.2"
LINUXDEPLOY="https://github.com/linuxdeploy/linuxdeploy/releases/download/continuous/linuxdeploy-x86_64.AppImage"
LINUXDEPLOY_QT="https://github.com/linuxdeploy/linuxdeploy-plugin-qt/releases/download/continuous/linuxdeploy-plugin-qt-x86_64.AppImage"
TINYTEX="https://github.com/giuspen/cherrytree/releases/download/v1.7.1/TinyTeX-1-v2022.04.04.tar.xz"
TINYTEX_SHA256="3025930f9c9e989c0cac59826f8ee126d677aec728d20537b9e53e13ace29020"

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
mkdir -p "${1:-${ROOT}/build-appimage}"
BUILD="$(cd "${1:-${ROOT}/build-appimage}" && pwd)"
DOWNLOADS="${DOWNLOADS:-${BUILD}/downloads}"
APPDIR="${BUILD}/AppDir"
APP_ID="io.github.martinakos.morello"
JOBS="${JOBS:-$(( ($(nproc) + 1) / 2 ))}"
mkdir -p "${DOWNLOADS}"

download() { # URL
  local file="${DOWNLOADS}/$(basename "$1")"
  [ -f "${file}" ] || { wget -q --timeout=30 --tries=3 -O "${file}.part" "$1" && mv "${file}.part" "${file}"; }
}

echo "downloads..."
download "${LINUXDEPLOY}"
download "${LINUXDEPLOY_QT}"
download "${TINYTEX}"
echo "${TINYTEX_SHA256}  ${DOWNLOADS}/$(basename "${TINYTEX}")" | sha256sum -c
chmod +x "${DOWNLOADS}"/linuxdeploy*.AppImage
if [ -z "${QT_DIR:-}" ]; then
  QT_DIR="${DOWNLOADS}/qt/${QT_VERSION}/gcc_64"
  if [ ! -x "${QT_DIR}/bin/qmake" ]; then
    python3 -m venv "${DOWNLOADS}/aqt"
    "${DOWNLOADS}/aqt/bin/pip" install -q aqtinstall
    "${DOWNLOADS}/aqt/bin/aqt" install-qt linux desktop "${QT_VERSION}" linux_gcc_64 -m qtimageformats -O "${DOWNLOADS}/qt"
  fi
fi

echo "build..."
# with libGL, which every desktop has and Qt uses too, in place of libOpenGL
cmake -S "${ROOT}" -B "${BUILD}/program" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr \
      -DCMAKE_PREFIX_PATH="${QT_DIR}" -DUSE_NCNN=ON -DBUILD_TESTING=OFF \
      -DOpenGL_GL_PREFERENCE=LEGACY
cmake --build "${BUILD}/program" -j "${JOBS}"

echo "files..."
rm -rf "${APPDIR}"
DESTDIR="${APPDIR}" cmake --install "${BUILD}/program" --strip > /dev/null
# LaTeX, in the folder where the program looks for it: usr/bin/x86_64-linux
rm -rf "${BUILD}/tinytex.part"
mkdir "${BUILD}/tinytex.part"
tar xf "${DOWNLOADS}/$(basename "${TINYTEX}")" -C "${BUILD}/tinytex.part"
cp -a "${BUILD}/tinytex.part/.TinyTeX/." "${APPDIR}/usr/"
rm -rf "${BUILD}/tinytex.part"
mkdir -p "${APPDIR}/usr/share/doc/morello"
cp "${ROOT}/license.txt" "${APPDIR}/usr/share/doc/morello/"

echo "AppImage..."
VERSION="$("${BUILD}/program/morello" --version | awk '{print $NF}')"
OUTPUT="${BUILD}/Morello-${VERSION}-x86_64.AppImage"
export QMAKE="${QT_DIR}/bin/qmake"
export LD_LIBRARY_PATH="${QT_DIR}/lib"
# the program must run where there is no FUSE too, such as in a container of a workflow
export APPIMAGE_EXTRACT_AND_RUN=1
# beside the plugin for X11, which is always added
PLATFORMS="$(cd "${QT_DIR}/plugins/platforms" && ls libqwayland*.so libqoffscreen.so)"
export EXTRA_PLATFORM_PLUGINS="${PLATFORMS//$'\n'/;}"
export EXTRA_QT_MODULES="waylandcompositor;svg"
export LINUXDEPLOY_OUTPUT_VERSION="${VERSION}"
cd "${BUILD}"
rm -f Morello*.AppImage
"${DOWNLOADS}/$(basename "${LINUXDEPLOY}")" --appdir "${APPDIR}" --plugin qt --output appimage \
  --desktop-file "${APPDIR}/usr/share/applications/${APP_ID}.desktop" \
  --icon-file "${APPDIR}/usr/share/icons/hicolor/scalable/apps/${APP_ID}.svg"
[ -f "${OUTPUT}" ] || mv Morello*.AppImage "${OUTPUT}"
echo "$(du -h "${OUTPUT}" | cut -f1) ${OUTPUT}"
