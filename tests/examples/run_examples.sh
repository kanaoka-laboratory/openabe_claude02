#!/bin/bash
###
### Continuous verification for examples/*.cpp.
###
### Builds every example under examples/ and runs it, treating a non-zero
### exit code as a failure. Every example in examples/ is itself written
### to be fail-closed (checks decrypt()/verify() return values explicitly,
### catches oabe::ZCryptoBoxException, returns non-zero on any failure) --
### this script's job is only to make sure that keeps being true after any
### change to the library or the examples, not to re-implement those
### checks itself.
###
### Requires a working OpenABE build environment (see docs/getting-started.md):
###   . ./env && make deps && make
### before running this script. This script does NOT install dependencies
### and does NOT modify the build in any destructive way (no 'make clean').
###
### Usage:
###   cd tests/examples && ./run_examples.sh
### or:
###   ./tests/examples/run_examples.sh   (from the repo root)
###
### Exit code: 0 if every example built and ran successfully, 1 otherwise.
###

set -u

RED='\033[0;31m'
GREEN='\033[0;32m'
PURPLE='\033[0;95m'
NC='\033[0m'

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "${SCRIPT_DIR}/../.." && pwd)"
EXAMPLES_DIR="${REPO_ROOT}/examples"

FAILURES=0
TOTAL=0

log() { printf "${PURPLE}[+] %s${NC}\n" "$1"; }
pass() { printf "${GREEN}[PASS]${NC} %s\n" "$1"; }
fail() { printf "${RED}[FAIL]${NC} %s\n" "$1"; FAILURES=$((FAILURES+1)); }

if [ -z "${ZROOT:-}" ]; then
    log "ZROOT is not set -- sourcing ${REPO_ROOT}/env"
    # shellcheck source=/dev/null
    . "${REPO_ROOT}/env"
fi

log "Building examples in ${EXAMPLES_DIR}"
if ! make -C "${EXAMPLES_DIR}" >"${SCRIPT_DIR}/build.log" 2>&1; then
    fail "build (see ${SCRIPT_DIR}/build.log)"
    echo "----- build.log tail -----"
    tail -n 40 "${SCRIPT_DIR}/build.log"
    exit 1
fi
pass "build"

EXAMPLE_BINARIES="test_cp test_kp test_pk test_pksig test_km test_persist"

for bin in ${EXAMPLE_BINARIES}; do
    TOTAL=$((TOTAL+1))
    path="${EXAMPLES_DIR}/${bin}"
    if [ ! -x "${path}" ]; then
        fail "${bin} (binary not found after build)"
        continue
    fi
    log "Running ${bin}"
    if ( cd "${EXAMPLES_DIR}" && "./${bin}" > "${SCRIPT_DIR}/${bin}.log" 2>&1 ); then
        pass "${bin}"
    else
        fail "${bin} (exit code $?, see ${SCRIPT_DIR}/${bin}.log)"
        tail -n 20 "${SCRIPT_DIR}/${bin}.log"
    fi
done

echo "----------------------------------------"
if [ "${FAILURES}" -eq 0 ]; then
    pass "All ${TOTAL} example(s) passed."
    exit 0
else
    fail "${FAILURES} of ${TOTAL} example(s) failed."
    exit 1
fi
