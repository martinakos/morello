#!/bin/bash
# Makes program_gtk.txt with a finished build of cherrytree-docmodel, whose files are only read.
# Usage: tests/reference/program_gtk.sh CHERRYTREE_DOCMODEL_FOLDER [OUTPUT]
# With MORELLO_SCENARIO_FULL=1 the whole page is there after every step, to look into a difference:
# the test writes the same of Morello in the folder of MORELLO_SCENARIO_FULL.
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
REFERENCE="$(cd "$1" && pwd)"
OUTPUT="$(readlink -f "${2:-${HERE}/program_gtk.txt}")"
WORK="$(mktemp -d)"
trap 'rm -rf "${WORK}"' EXIT
TEST=tests/CMakeFiles/run_tests_with_x_2.dir

# the commands that the build of cherrytree-docmodel uses for one of its own test programs
xvfb-run -a ninja -C "${REFERENCE}/build" -t commands run_tests_with_x_2 > "${WORK}/commands"
COMPILE="$(grep -- "-c .*/tests_read_write.cpp" "${WORK}/commands" | sed 's/ -MD .*//')"
LINK="$(grep -- "-o run_tests_with_x_2 " "${WORK}/commands" | sed 's/^: && //; s/ -Wl,--dependency-file=[^ ]*//; s/ && .*//')"
LIBRARIES="${LINK#*-o run_tests_with_x_2 }"

cd "${REFERENCE}/build"
${COMPILE} -I"${HERE}" -o "${WORK}/program_gtk.o" -c "${HERE}/program_gtk.cpp"
g++ -o "${WORK}/program_gtk" "${WORK}/program_gtk.o" ${TEST}/__/src/ct/icons.gresource.cc.o ${LIBRARIES}
# each list of steps in its own program, at the same time
for seed in 1 2 3 4 5 6; do
  mkdir -p "${WORK}/${seed}/config"
  mkdir -m 700 "${WORK}/${seed}/run"
  cp "${HERE}"/../data/test_document.ctb "${WORK}/${seed}/document.ctb"
  env WAYLAND_DISPLAY=none GDK_BACKEND=x11 XDG_CONFIG_HOME="${WORK}/${seed}/config" XDG_RUNTIME_DIR="${WORK}/${seed}/run" \
    LC_ALL=C.UTF-8 xvfb-run -a "${WORK}/program_gtk" "${WORK}/${seed}/document.ctb" "${seed}" > "${WORK}/${seed}/output" &
done
wait
cat "${WORK}"/[1-6]/output > "${OUTPUT}"
