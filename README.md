# Talon

Talon is an experimental, kernel-level mini EDR for Linux. It is being built as a Loadable Kernel Module (LKM) that aims to detect well-known LKM rootkit and injection techniques: DKOM-hidden modules, syscall and function hooks, ptrace-based injection, and C2 beacon patterns. It is the defensive counterpart to the author's offensive projects Titan-Rootkit, Needle and Vortex-C2.

> **Status: early development (phase 1).** The repository contains a single kernel module with an event channel, not yet tested in a VM. **Nothing is detected yet.** The table below is kept honest on purpose.

## Status

| Component | Status | Notes |
| --- | --- | --- |
| `core` (event ring, `/dev/talon`, symbol resolver, self-unload alarm) | Draft, not yet tested in a VM | Builds on 6.8 and 7.0 headers |
| `module_watch` | Skeleton | Registers a module notifier only. Detects nothing yet; see [limitations](docs/THREAT-MODEL.md) |
| `syscall_watch` | Planned (phase 4) | Syscall table and function hook integrity |
| `proc_watch` | Planned (phase 5) | ptrace and process memory injection |
| `net_watch` | Planned (phase 6) | Netfilter events and beacon scoring |
| Userspace daemon and CLI | Planned (phase 3) | Rules, scoring, JSON log |

See [docs/ROADMAP.md](docs/ROADMAP.md) for the exit criteria of each phase and [docs/THREAT-MODEL.md](docs/THREAT-MODEL.md) for what Talon does and does not claim.

## Supported targets

- Architecture: x86-64 only (for now).
- Kernels: Linux 6.6 and newer is the target window. CI compiles the modules against the headers of the runner's own kernel and against the linux-6.6.y and linux-6.12.y stable trees, but only compile and link; the modules are not loaded in CI. The modules were also built by hand against Ubuntu's 6.8 and 7.0 headers and against Fedora 45's 7.3.6 kernel.
- Required kernel options: `CONFIG_MODULES`, `CONFIG_KPROBES`, `CONFIG_KALLSYMS_ALL`.

## Build

Install the kernel headers for the running kernel:

```sh
# Fedora
sudo dnf install -y kernel-devel-$(uname -r) make gcc

# Debian / Ubuntu
sudo apt install -y linux-headers-$(uname -r) build-essential
```

Build:

```sh
make
```

To build against another kernel tree: `make KDIR=/path/to/kernel/build`.

## Try it (use a disposable VM)

Loading kernel modules can crash the machine, and Talon is not yet hardened. Run it in a throwaway virtual machine, never on your main system. On systems with Secure Boot enabled, unsigned modules will not load without signing.

```sh
make load      # insmod kernel/talon.ko
sudo python3 tools/talon_read.py   # in a second terminal: prints events as JSON
make unload    # the reader prints an UNLOAD_ATTEMPT event
```

## License

GPL-2.0-only. See [LICENSE](LICENSE).
