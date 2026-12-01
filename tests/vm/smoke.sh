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
# The rmmod tool refuses to call delete_module() while the module is in use
# (it reads /sys/module/talon/refcnt first), so it would never reach the
# kernel while the reader holds /dev/talon. We therefore issue the
# delete_module syscall directly. The kprobe fires on syscall entry, so the
# alarm is raised even though the call fails with EAGAIN.
timeout 20 python3 tools/talon_read.py >"$TMP/r3.out" 2>"$TMP/r3.err" &
R3=$!
sleep 1
kill -0 "$R3" 2>/dev/null || fail "third reader died early (stderr: $(cat "$TMP/r3.err"))"

res=$(python3 -c '
import ctypes, os
libc = ctypes.CDLL(None, use_errno=True)
NR_DELETE_MODULE = 176  # x86-64
ret = libc.syscall(NR_DELETE_MODULE, b"talon", os.O_NONBLOCK)
print(os.getpid(), ctypes.get_errno() if ret else 0)
') || fail "could not issue the delete_module syscall"
caller_pid=${res% *}
err=${res#* }
[ "$err" = "11" ] || fail "delete_module returned errno $err, expected 11 (EAGAIN)"

line=$(first_line "$TMP/r3.out") ||
    fail "no event after delete_module (stderr: $(cat "$TMP/r3.err"))"
printf '%s' "$line" | python3 -c '
import json, sys
ev = json.loads(sys.stdin.readline())
ok = ev.get("type_name") == "UNLOAD_ATTEMPT" and ev.get("pid") == int(sys.argv[1])
sys.exit(0 if ok else 1)
' "$caller_pid" || fail "expected UNLOAD_ATTEMPT with pid $caller_pid, got: $line"
pass "UNLOAD_ATTEMPT raised with the caller pid"

# --- Check 6: clean unload once the reader is closed ----------------------
stop "$R3"
R3=""
rmmod talon || fail "rmmod failed after the reader was closed"
pass "module unloads cleanly"
