#!/usr/bin/env bash
#
# CLI and companion script integration tests for volgen.
#
set -u

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT_DIR="$(cd "${SCRIPT_DIR}/.." && pwd)"
VOLGEN="${ROOT_DIR}/volgen"
VOLDIFF="${ROOT_DIR}/bin/voldiff.sh"
MKISO="${ROOT_DIR}/bin/mkiso.sh"

passed=0
failed=0

pass() {
    echo "[PASS] $1"
    passed=$((passed + 1))
}

fail() {
    echo "[FAIL] $1"
    failed=$((failed + 1))
}

assert_exit_zero() {
    local desc="$1"
    shift
    if "$@" >/dev/null 2>&1; then
        pass "$desc"
    else
        fail "$desc"
    fi
}

assert_exit_nonzero() {
    local desc="$1"
    shift
    if "$@" >/dev/null 2>&1; then
        fail "$desc"
    else
        pass "$desc"
    fi
}

if [ ! -x "$VOLGEN" ]; then
    echo "Error: $VOLGEN binary not found. Build volgen first."
    exit 1
fi

# 1. Basic CLI flags
assert_exit_zero "volgen -V" "$VOLGEN" -V
assert_exit_zero "volgen --version" "$VOLGEN" --version
assert_exit_zero "volgen -h" "$VOLGEN" -h
assert_exit_zero "volgen --help" "$VOLGEN" --help

# 2. Invalid CLI flags & error handling
assert_exit_nonzero "volgen rejects unknown long option" "$VOLGEN" --not-a-real-flag /tmp
assert_exit_nonzero "volgen rejects -s 0" "$VOLGEN" -L -s 0 /tmp
assert_exit_nonzero "volgen rejects -s -10" "$VOLGEN" -L -s -10 /tmp
assert_exit_nonzero "volgen rejects -s abc" "$VOLGEN" -L -s abc /tmp
assert_exit_nonzero "volgen rejects nonexistent target" "$VOLGEN" -L /tmp/volgen_no_such_dir_12345
assert_exit_nonzero "volgen handles repeated -a with bad target cleanly" \
    "$VOLGEN" -a /tmp/volgen_a1 -a /tmp/volgen_a2 /tmp/volgen_no_such_dir_12345

# 3. Integration tests against /data01/pub (if present)
if [ -d "/data01/pub" ]; then
    out=$("$VOLGEN" -L -D -s 1000 /data01/pub 2>&1)
    rc=$?
    if [ $rc -eq 0 ] && echo "$out" | grep -q "Number of volumes ="; then
        pass "volgen -L -D -s 1000 /data01/pub"
    else
        fail "volgen -L -D -s 1000 /data01/pub (rc=$rc)"
    fi

    tmp_arch=$(mktemp -d /tmp/volgen_cli_arch_XXXXXX)
    rmdir "$tmp_arch"

    if "$VOLGEN" -a "$tmp_arch" -s 1000 /data01/pub >/dev/null 2>&1 && [ -d "${tmp_arch}/Volume_01" ]; then
        pass "volgen -a <tmp> -s 1000 /data01/pub generates Volume_01"
    else
        fail "volgen -a <tmp> -s 1000 /data01/pub generates Volume_01"
    fi

    # Running again against existing archive dir must abort
    assert_exit_nonzero "volgen aborts when archive dir already exists" \
        "$VOLGEN" -a "$tmp_arch" -s 1000 /data01/pub

    # Exercise bin/voldiff.sh with -d <tmp_arch>
    diff_out=$(cd /data01/pub && bash "$VOLDIFF" -d "$tmp_arch" hadoop 2>&1)
    diff_rc=$?
    if [ $diff_rc -eq 0 ] && echo "$diff_out" | grep -q "Total items"; then
        pass "voldiff.sh -d <tmp_arch> hadoop"
    else
        fail "voldiff.sh -d <tmp_arch> hadoop (rc=$diff_rc)"
    fi

    rm -rf "$tmp_arch"
else
    echo "[SKIP] /data01/pub not available for CLI integration tests"
fi

# 4. Companion script sanity checks
assert_exit_zero "voldiff.sh --help" bash "$VOLDIFF" --help
assert_exit_zero "voldiff.sh --version" bash "$VOLDIFF" --version
assert_exit_zero "mkiso.sh --help" bash "$MKISO" --help
assert_exit_zero "mkiso.sh --version" bash "$MKISO" --version

echo ""
echo "CLI Summary: $passed passed, $failed failed."
[ "$failed" -eq 0 ]
