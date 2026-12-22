# Builds and runs one test suite and shows its failing checks (WSL). From PowerShell:
#   wsl bash -l /mnt/c/<path to this repo>/tools/run_one_suite_wsl.sh web_api
REPO="$(cd "$(dirname "$0")/.." && pwd)"
cd "$REPO/tests" || exit 1
export ARDUINOJSON="${ARDUINOJSON:-$REPO/../../libraries/discreet_libraries/ArduinoJson/src}"
export TMPDIR=/tmp/one_suite; mkdir -p $TMPDIR
line=$(grep -E "^b $1 " run_all.sh) || { echo "no suite $1"; exit 1; }
sed '/^echo "== building/q' run_all.sh | grep -vE "^echo|^b |^#!" > /tmp/one_suite/pre.sh
{ cat /tmp/one_suite/pre.sh; echo "$line"; } > ./.one_suite.sh
bash ./.one_suite.sh; rm -f ./.one_suite.sh; cat /tmp/one_suite/discreet_tests/$1.log 2>/dev/null | grep -iE "fail|✗" | head -10
