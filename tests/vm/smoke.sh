# SPDX-License-Identifier: GPL-2.0-only
# shellcheck shell=sh
#
# Smoke test for a loaded talon.ko. Called by run.sh (root, repo root).

set -eu

TMP=$(mktemp -d "${TMPDIR:-/tmp}/talon-smoke.XXXXXX")
R1=""
R3=""

stop() {
    if [ -n "$1" ]; then
        kill "$1" 2>/dev/null || true
        wait "$1" 2>/dev/null || true
    fi
}

cleanup() {
    trap - EXIT
    stop "$R1"
    stop "$R3"
    rm -rf "$TMP"
}
trap cleanup EXIT

pass() { printf 'PASS: %s\n' "$1"; }
fail() { printf 'FAIL: %s\n' "$1" >&2; exit 1; }

# Print the first line of file $1 once it is complete, waiting up to 5 s.
# Exit status 1 on timeout.
first_line() {
    python3 -c '
import sys, time
deadline = time.monotonic() + 5.0
while time.monotonic() < deadline:
    with open(sys.argv[1], encoding="utf-8") as f:
        line = f.readline()
    if line.endswith("\n"):
        print(line, end="")
        sys.exit(0)
    time.sleep(0.05)
sys.exit(1)
' "$1"
}

# --- Check 1: device node -------------------------------------------------
[ -c /dev/talon ] || fail "/dev/talon is missing or not a character device"
mode=$(stat -c '%a' /dev/talon)
[ "$mode" = "600" ] || fail "/dev/talon has mode $mode, expected 600"
pass "/dev/talon is a character device with mode 600"

# --- Check 2: the LOADED event emitted at load time -----------------------
timeout 20 python3 tools/talon_read.py >"$TMP/r1.out" 2>"$TMP/r1.err" &
R1=$!
line=$(first_line "$TMP/r1.out") ||
    fail "no event from the first reader (stderr: $(cat "$TMP/r1.err"))"
printf '%s' "$line" | python3 -c '
import json, sys
ev = json.loads(sys.stdin.readline())
sys.exit(0 if ev.get("type_name") == "LOADED" else 1)
' || fail "first event is not LOADED: $line"
pass "first event is LOADED"

# --- Check 3: a second reader is refused ----------------------------------
rc=0
timeout 5 python3 tools/talon_read.py >"$TMP/r2.out" 2>"$TMP/r2.err" || rc=$?
[ "$rc" -eq 3 ] || fail "second reader exited with $rc, expected 3 (stderr: $(cat "$TMP/r2.err"))"
pass "second reader is refused (exit 3, device busy)"

stop "$R1"
R1=""

# --- Check 4: a small read buffer is rejected -----------------------------
python3 -c '
import errno, os, sys
fd = os.open("/dev/talon", os.O_RDONLY)
try:
    os.read(fd, 100)
except OSError as exc:
    sys.exit(0 if exc.errno == errno.EINVAL else 1)
finally:
    os.close(fd)
sys.exit(1)
' || fail "read with a 100-byte buffer did not fail with EINVAL"
pass "read with a 100-byte buffer fails with EINVAL"

# --- Check 5: self-unload alarm -------------------------------------------
# The reader holds /dev/talon open, so rmmod is expected to fail with "in
# use". That is fine: the kprobe on delete_module fires on syscall entry,
# before the module core checks its reference count. After capturing the
# event we stop the reader and retry rmmod once, which must succeed.
timeout 20 python3 tools/talon_read.py >"$TMP/r3.out" 2>"$TMP/r3.err" &
R3=$!
sleep 1
kill -0 "$R3" 2>/dev/null || fail "third reader died early (stderr: $(cat "$TMP/r3.err"))"

rmmod talon 2>/dev/null &
RM=$!
wait "$RM" || true

line=$(first_line "$TMP/r3.out") ||
    fail "no event after rmmod (stderr: $(cat "$TMP/r3.err"))"
printf '%s' "$line" | python3 -c '
import json, sys
ev = json.loads(sys.stdin.readline())
sys.exit(0 if ev.get("type_name") == "UNLOAD_ATTEMPT" and ev.get("pid", 0) > 0 else 1)
' || fail "expected UNLOAD_ATTEMPT with a pid, got: $line"
pass "UNLOAD_ATTEMPT raised with a pid"

stop "$R3"
R3=""
if grep -q '^talon ' /proc/modules; then
    rmmod talon || fail "rmmod failed after the reader was closed"
fi
pass "module unloads cleanly"
