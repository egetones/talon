# SPDX-License-Identifier: GPL-2.0-only
# shellcheck shell=sh
#
# Build, load and smoke test talon.ko. Run inside a disposable VM:
#   sudo sh tests/vm/run.sh

set -eu

SCRIPT_DIR=$(CDPATH='' cd -- "$(dirname -- "$0")" && pwd)
REPO_ROOT=$(CDPATH='' cd -- "$SCRIPT_DIR/../.." && pwd)
cd "$REPO_ROOT"

DMESG_BEFORE=""

cleanup() {
    rc=$?
    trap - EXIT

    if grep -q '^talon ' /proc/modules 2>/dev/null; then
        rmmod talon >/dev/null 2>&1 || true
    fi

    if [ -n "$DMESG_BEFORE" ]; then
        now=$(dmesg | wc -l | tr -d ' ')
        if [ "$now" -lt "$DMESG_BEFORE" ]; then
            start=1
        else
            start=$((DMESG_BEFORE + 1))
        fi
        errors=$(dmesg | tail -n +"$start" |
            grep -E 'BUG:|WARNING:|KASAN|lockdep|Oops' || true)
        if [ -n "$errors" ]; then
            printf 'FAIL: kernel diagnostic in dmesg after loading talon:\n%s\n' \
                "$errors" >&2
            rc=1
        fi
    fi

    if [ "$rc" -ne 0 ]; then
        printf -- '--- last 30 dmesg lines containing talon ---\n' >&2
        dmesg | grep talon | tail -n 30 >&2 || true
        printf 'FAIL\n' >&2
        exit "$rc"
    fi

    printf 'PASS\n'
    exit 0
}

trap cleanup EXIT

if [ "$(id -u)" -ne 0 ]; then
    printf 'FAIL: run as root: sudo sh tests/vm/run.sh\n' >&2
    exit 1
fi

if [ "${TALON_ALLOW_BARE_METAL:-0}" != "1" ]; then
    if ! command -v systemd-detect-virt >/dev/null 2>&1 ||
       ! systemd-detect-virt --quiet; then
        printf 'FAIL: not a VM (set TALON_ALLOW_BARE_METAL=1 to override)\n' >&2
        exit 1
    fi
fi

if grep -q '^talon ' /proc/modules 2>/dev/null; then
    printf 'FAIL: talon is already loaded; unload it first\n' >&2
    exit 1
fi

if [ "${TALON_SKIP_BUILD:-0}" != "1" ]; then
    printf 'INFO: building talon.ko\n'
    make
fi

if [ ! -f kernel/talon.ko ]; then
    printf 'FAIL: kernel/talon.ko not found (build it first)\n' >&2
    exit 1
fi

DMESG_BEFORE=$(dmesg | wc -l | tr -d ' ')

printf 'INFO: loading kernel/talon.ko\n'
insmod kernel/talon.ko

printf 'INFO: running smoke tests\n'
sh "$SCRIPT_DIR/smoke.sh"
