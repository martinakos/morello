#!/bin/bash
# Get the spelling dictionaries for the packages of Windows and macOS. Linux has its own ones.
# Usage: scripts/get_dictionaries.sh BUILD_DIR
# They go into BUILD_DIR/hunspell. They come from an older commit of this repository, which still has them.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
COMMIT=41bb27b9cada5e02f39e73439b9b63cc4c9b9ede
mkdir -p "$1"
BUILD="$(cd "$1" && pwd)"

cd "${ROOT}"
git cat-file -e "${COMMIT}^{tree}" 2> /dev/null || git fetch --quiet --depth 1 origin "${COMMIT}"
rm -rf "${BUILD}/hunspell"
git archive "${COMMIT}" hunspell | tar -x -C "${BUILD}"
test -f "${BUILD}/hunspell/en_US.dic"
echo "$(find "${BUILD}/hunspell" -name '*.dic' | wc -l | tr -d ' ') dictionaries in ${BUILD}/hunspell"
