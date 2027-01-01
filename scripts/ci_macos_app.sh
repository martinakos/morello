#!/bin/bash
# Check that the app in a .dmg works on a Mac without Homebrew: install it, take Homebrew away,
# open a document as the Finder does, export it, and connect an AI agent.
# Usage: scripts/ci_macos_app.sh DMG LOG_DIR
# It moves Homebrew and installs an app: only for a computer of the GitHub workflows.
set -uo pipefail
[ -n "${GITHUB_ACTIONS:-}" ] || { echo "Only for the GitHub workflows"; exit 1; }

DMG="$1"
LOGS="$(mkdir -p "$2" && cd "$2" && pwd)"
APP="/Applications/Morello.app"
EXE="${APP}/Contents/MacOS/morello"
BREW="$(brew --prefix)"
CONFIG="${HOME}/.config/morello"
TEST_DIR="$(mktemp -d)"
PYTHON=/usr/bin/python3
FAILED=0

ok() { echo "ok: $1"; }
fail() { echo "::error title=macOS app::$1"; FAILED=1; }
check() { # MESSAGE COMMAND...
  local message="$1"; shift
  if "$@"; then ok "${message}"; else fail "NOT: ${message}"; fi
}
limit() { perl -e 'alarm shift; exec @ARGV' "$@"; } # SECONDS COMMAND...
bring_homebrew_back() { [ -d "${BREW}.away" ] && sudo mv "${BREW}.away" "${BREW}"; }
trap bring_homebrew_back EXIT

VOLUME="$(hdiutil attach -nobrowse "${DMG}" | grep -o '/Volumes/.*' | tail -1)"
check "the dmg has a link to the Applications folder" test -L "${VOLUME}/Applications"
cp -R "${VOLUME}/Morello.app" /Applications/
hdiutil detach "${VOLUME}" > /dev/null
check "the signature of the installed app is valid" codesign --verify --deep --strict "${APP}"

# the first path of a library is its own name, which nobody loads
libraries_not_found() {
  find "${APP}/Contents" -type f \( -name '*.dylib' -o -path '*.framework/Versions/*/Qt*' -o -name morello \) | while read -r file; do
    own_name="$(otool -D "${file}" | sed 1d)"
    otool -L "${file}" | awk '/^\t/ {print $1}' | while read -r path; do
      case "${path}" in
        "${own_name}" | /usr/lib/* | /System/*) ;;
        @rpath/*) [ -e "${APP}/Contents/Frameworks/${path#@rpath/}" ] || echo "${path}" ;;
        @executable_path/*) [ -e "${APP}/Contents/MacOS/${path#@executable_path/}" ] || echo "${path}" ;;
        @loader_path/*) [ -e "$(dirname "${file}")/${path#@loader_path/}" ] || echo "${path}" ;;
        *) echo "${path}" ;;
      esac
    done
  done | sort -u
}
OTHER_PATHS="$(libraries_not_found)"
check "all the libraries are in the app or part of macOS ${OTHER_PATHS}" test -z "${OTHER_PATHS}"

sudo mv "${BREW}" "${BREW}.away"
cp tests/data/test_document.ctb "${TEST_DIR}/document.ctbx"
export PATH=/usr/bin:/bin:/usr/sbin:/sbin

check "the program starts" limit 60 "${EXE}" --version

# as with a double-click on the document
LSREGISTER=/System/Library/Frameworks/CoreServices.framework/Frameworks/LaunchServices.framework/Support/lsregister
"${LSREGISTER}" -f "${APP}"
mkdir -p "${CONFIG}"
printf '[editor]\nenable_spell_check=true\nspell_check_lang=en_US\n' > "${CONFIG}/config.cfg"
open -n --stdout "${LOGS}/app.log" --stderr "${LOGS}/app.log" "${TEST_DIR}/document.ctbx"
sleep 25
PID="$(pgrep -f "${EXE}" | head -1)"
if [ -n "${PID}" ]; then
  ok "the document opens in the app"
  screencapture -x "${LOGS}/app.png" || echo "no picture of the screen"
  lsof -p "${PID}" > "${LOGS}/files.log" 2> /dev/null
  check "the app uses nothing of Homebrew" bash -c "! grep -E '/opt/homebrew|/usr/local/(lib|opt|Cellar)' '${LOGS}/files.log'"
  check "the app has the document open" grep -q document.ctbx "${LOGS}/files.log"
  check "the app has a dictionary" bash -c "find '${APP}/Contents/Resources' -name en_US.dic | grep -q ."
  check "the dictionary works" bash -c "! grep -iE '\\[warning\\].*dictionary' '${LOGS}/app.log'"
  kill "${PID}" 2> /dev/null; sleep 3
  kill -9 "${PID}" 2> /dev/null
  # a document with nothing to save, so that Quit does not ask
  rm -f "${CONFIG}/config.cfg"
  cp tests/data/test_rich_table.ctbx "${TEST_DIR}/table.ctbx"
  open -n --stdout "${LOGS}/app2.log" --stderr "${LOGS}/app2.log" "${TEST_DIR}/table.ctbx"
  sleep 15
  PID="$(pgrep -f "${EXE}" | head -1)"
  check "the app starts again" test -n "${PID}"
  limit 20 osascript -e 'tell application "Morello" to quit'
  sleep 5
  check "Quit ends the app" bash -c "! kill -0 ${PID:-0} 2> /dev/null"
  check "Quit saves the settings" grep -q table.ctbx "${CONFIG}/config.cfg"
  pkill -f "${EXE}"; sleep 2
else
  fail "the document does not open in the app"
fi

mkdir "${TEST_DIR}/html" "${TEST_DIR}/pdf"
limit 120 "${EXE}" -S "${TEST_DIR}/document.ctbx" -x "${TEST_DIR}/html" -w > "${LOGS}/export_html.log" 2>&1
check "HTML export works" bash -c "find '${TEST_DIR}/html' -name '*.html' | grep -q ."
check "HTML export has the styles" bash -c "find '${TEST_DIR}/html' -name 'styles*.css' | grep -q ."
limit 120 "${EXE}" -S "${TEST_DIR}/document.ctbx" -p "${TEST_DIR}/pdf" -w > "${LOGS}/export_pdf.log" 2>&1
check "PDF export works" bash -c "find '${TEST_DIR}/pdf' -name '*.pdf' -size +10k | grep -q ."

check "the app reads the images" limit 120 "${PYTHON}" scripts/ci_read_pictures.py "${EXE}"
rm -f "${CONFIG}/config.cfg"
check "an AI agent can use the app" limit 180 "${PYTHON}" scripts/ci_agent_access.py "${EXE}" tests/data/test_rich_table.ctbx

PROBLEMS="$(cat "${LOGS}"/*.log | grep -v '^COMMAND' | grep -iE '\[(warning|error|critical)\]|dyld|not found' | sed 's/^.*\] \[/[/' | sort -u | head -20)"
[ -z "${PROBLEMS}" ] || echo "::warning title=macOS app messages::$(echo "${PROBLEMS}" | sed 's/%/%25/g' | awk '{printf "%s%%0A", $0}')"
[ ${FAILED} = 0 ] && echo "::notice title=macOS app::works without Homebrew"
exit ${FAILED}
