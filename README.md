# Talon

Talon is an experimental, kernel-level mini EDR for Linux. It is being built as a Loadable Kernel Module (LKM) that aims to detect well-known LKM rootkit and injection techniques: DKOM-hidden modules, syscall and function hooks, ptrace-based injection, and C2 beacon patterns. It is the defensive counterpart to the author's offensive projects Titan-Rootkit, Needle and Vortex-C2.

> **Status: early development (phase 0).** The repository currently contains a loadable skeleton and one experimental module. **Nothing is detected yet.** The table below is kept honest on purpose.

## Status

| Component | Status | Notes |
| --- | --- | --- |
| `core` (module lifecycle, `/proc/talon`) | Working skeleton | Root-only liveness endpoint |
| `module_watch` | Experimental | Dumps the raw kernel module list. Detects nothing yet; see [limitations](docs/THREAT-MODEL.md) |
| Event channel (`/dev/talon`) | Planned (phase 1) | Versioned event records read by a userspace daemon |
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
make load      # insmod the modules
make check     # print /proc/talon, /proc/talon_modules and recent dmesg lines
make unload
```

## License

GPL-2.0-only. See [LICENSE](LICENSE).
