# VM smoke test

Builds `talon.ko`, loads it and checks the basic behaviour of the Phase 1
event channel. `talon.ko` has been compiled against Linux 6.8 and 7.0 headers
but this harness is the first time it is actually loaded.

## Prepare the VM

- x86-64 Fedora or Ubuntu guest, kernel 6.6 or newer.
- Install headers and tools:
  - Fedora: `sudo dnf install -y kernel-devel-$(uname -r) gcc make kmod python3`
  - Ubuntu: `sudo apt install -y linux-headers-$(uname -r) build-essential kmod python3`
- Turn Secure Boot off (the module is unsigned).
- Take a snapshot before the first run. The module installs kprobes; a bug can hang the guest.
- A debug kernel (`CONFIG_KASAN`, `CONFIG_PROVE_LOCKING`) is preferred but optional.

## Run

From the repository root inside the VM:

    sudo sh tests/vm/run.sh

`run.sh` refuses to run outside a VM unless `TALON_ALLOW_BARE_METAL=1` is set.
It records the `dmesg` length, loads the module, runs `smoke.sh`, unloads the
module and fails if any new `dmesg` line contains `BUG:`, `WARNING:`, `KASAN`,
`lockdep` or `Oops`.

## What the checks prove

1. `/dev/talon` is a character device with mode 600.
2. The first event a reader sees is `LOADED` (ring, read path and Python reader work together).
3. A second simultaneous reader is refused with exit status 3 (single reader).
4. `read()` with a 100-byte buffer fails with `EINVAL` (record-atomic contract).
5. A direct `delete_module` syscall for `talon` (which fails with EAGAIN while the reader is open) raises `UNLOAD_ATTEMPT` carrying the caller pid.
6. `rmmod talon` succeeds once the reader is closed.

## Reading a failure

A failing check prints `FAIL: <reason>`. `run.sh` then prints the last 30
`dmesg` lines containing `talon`. If the guest hangs, read the hypervisor
console log and restore the snapshot.
