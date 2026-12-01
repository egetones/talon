# Talon Architecture (Phase 1 Foundation)

Talon is an experimental, defensive, kernel-level mini EDR for x86-64 Linux (kernel 6.6 and newer, licensed under GPL-2.0-only). It consists of a single Loadable Kernel Module (`talon.ko`) that publishes structured binary events through `/dev/talon` and a userspace reader that consumes the stream.

Phase 1 provides the core foundation: the wire protocol, an atomic-safe event ring, a character device interface, a kernel symbol resolver, and a self-unload probe. Detection capabilities are not implemented yet and belong to Phase 2 and later (see [ROADMAP.md](ROADMAP.md) and [THREAT-MODEL.md](THREAT-MODEL.md)).

## Components

The repository separates the kernel module, shared wire definitions, host verification, and userspace tooling:
```
include/talon_event.h              Shared C wire format definitions
kernel/
  Kbuild                           Builds talon.ko
  talon_internal.h                 Internal kernel declarations
  core/
    main.c                         Module init/exit and LOADED emission
    events.c                       1024-slot event ring, seq numbers, drop counter
    chardev.c                      /dev/talon misc character device
    symbols.c                      Kprobe-based kallsyms_lookup_name resolver
    selfwatch.c                    Kprobe alarm on __x64_sys_delete_module
  module_watch/
    module_watch.c                 Module notifier skeleton (no detection logic)
tools/
  talon_read.py                    Reference Python reader (JSON lines output)
  tests/test_talon_read.py         Unit tests for the Python reader
tests/host/                        Host-side header layout check
```

### Kernel Module (`talon.ko`)

* **Lifecycle (`kernel/core/main.c`):** Initializes the event ring, the symbol resolver, the character device, the self-watch probe, and the module-watch notifier in that order during module load (unwinding on failure), then emits `TALON_EV_LOADED`. Tears components down in reverse order on unload.
* **Event Ring (`kernel/core/events.c`):** Maintains a fixed-capacity ring buffer of 1024 slots, assigns monotonic 64-bit sequence numbers (`seq`), counts lost events when the ring is full, and exposes `talon_emit()` to event producers.
* **Character Device (`kernel/core/chardev.c`):** Registers `/dev/talon` as a misc device with mode `0600` and requires `CAP_SYS_ADMIN` to open. Only one open reader is permitted at a time; a second `open()` fails with `EBUSY`. Implements record-atomic `read()`, `O_NONBLOCK` (`EAGAIN` when empty), and `poll()`.
* **Symbol Resolver (`kernel/core/symbols.c`):** Resolves non-exported kernel symbols at runtime. Because `kallsyms_lookup_name` is not exported to modules, `symbols.c` uses a kprobe to obtain its address, applies an `endbr64` adjustment, and sanity-checks the resulting address before use.
* **Self-Watch (`kernel/core/selfwatch.c`):** Attaches a kprobe to `__x64_sys_delete_module`. When the module name passed to `delete_module` is `"talon"`, the probe emits `TALON_EV_UNLOAD_ATTEMPT` with the caller's `tgid`. The probe fires on syscall entry, so the alarm is raised even when the unload then fails (for example with `EAGAIN` because the device is open). It cannot prevent unloading.
* **Module Watch Skeleton (`kernel/module_watch/module_watch.c`):** Registers a kernel module notifier skeleton. It currently detects nothing.

### Userspace and Host Checks

* **Reference Reader (`tools/talon_read.py`):** Opens `/dev/talon` unbuffered, enforces exact record framing, skips unknown wire versions using `size`, and writes one JSON object per line. See [EVENT-FORMAT.md](EVENT-FORMAT.md) for the complete wire specification.
* **Tests (`tools/tests/test_talon_read.py`, `tests/host/`):** Python `unittest` suite covering stream decoding, short reads, truncation, and invalid record sizes, alongside host-side layout checks for `include/talon_event.h`.

## Event Data Flow

1. **Emission:** An event producer (such as `main.c` on load or `selfwatch.c` inside its kprobe handler) calls `talon_emit()` with an event type, the caller `tgid` (`0` if none), and an optional small payload (at most 32 bytes in the current ring).
2. **Ring Insertion:** `events.c` acquires the ring spinlock, assigns the next monotonic `seq` number, and records the timestamp (`ts_ns`, nanoseconds since boot). If a free slot is available in the 1024-slot ring, the record is stored; if all 1024 slots are full, the event is dropped and the drop counter is incremented.
3. **Reader Wakeup:** When records become available, waiting readers blocked in `read()` or `poll()` on `/dev/talon` are woken.
4. **Delivery:** When the single userspace reader calls `read()` with a buffer of at least 4096 bytes, `chardev.c` asks `events.c` for as many whole records as fit. If events were lost since the last read, `events.c` synthesizes a `TALON_EV_DROPPED` record and places it first, followed by the queued records.
5. **Decoding:** The userspace reader (`tools/talon_read.py`) parses each 32-byte little-endian header and payload and prints newline-delimited JSON.

## Design Invariants

### Safe Emission in Atomic Context

Event producers run in contexts such as kprobe handlers (`selfwatch.c`) where sleeping is forbidden:

* Ring state is protected by a spinlock rather than a sleeping lock.
* Storage for all 1024 ring slots is a static array; `talon_emit()` performs no dynamic memory allocation (`kmalloc`/`vmalloc`).
* Each slot is 64 bytes (32-byte header plus at most 32 bytes of payload) and records are copied inline. The 4096-byte `TALON_MAX_RECORD` is the wire-format limit and the minimum `read()` buffer, not the in-kernel record size.

### Drop-on-Full Instead of Blocking

When the 1024-slot ring fills up—either because no userspace reader has `/dev/talon` open or because events are produced faster than userspace reads them—`talon_emit()` drops incoming events instead of blocking:

* Producers executing inside kprobe or syscall paths cannot block waiting for a userspace reader without risking stalls or deadlocks.
* Dropping preserves bounded, non-blocking execution in the kernel path.
* Event loss remains observable to userspace: dropped events still consume `seq` numbers (leaving visible sequence gaps), and the next `read()` delivers a `TALON_EV_DROPPED` record carrying the count of lost events before subsequent queued records.

## What Does Not Exist Yet

Phase 1 implements only the module skeleton, symbol resolver, event ring, `/dev/talon` character device, self-unload probe, and userspace reader. None of the following capabilities exist yet and are planned for Phase 2 and later (see [ROADMAP.md](ROADMAP.md) and [THREAT-MODEL.md](THREAT-MODEL.md)):

* **No LKM rootkit or hidden module detection:** `kernel/module_watch/module_watch.c` is only a skeleton notifier and detects nothing.
* **No syscall or kernel function hook detection:** Verification of syscall tables, kernel text, or ftrace/kprobe hooks is not implemented.
* **No process or ptrace injection detection:** Monitoring of `ptrace` or cross-process memory/execution injection is not implemented.
* **No C2 beacon detection:** Network activity monitoring and beacon analysis are not implemented.
* **No userspace daemon or automated response:** Only the CLI decoder (`tools/talon_read.py`) exists; background alerting, correlation, and remediation do not exist.
* **Limited runtime verification:** `talon.ko` builds against Linux 6.6, 6.8, 7.0 and Fedora's 7.3.6 headers, and a smoke test (`tests/vm/`) has loaded it on a GitHub Actions runner running Ubuntu's 7.0 Azure kernel. It has not been run on a KASAN or lockdep debug kernel, on IBT hardware, or under load, and it is not hardened.
