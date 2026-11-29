# Talon Threat Model (draft)

This document states what Talon claims, what it assumes, and where it cannot help. It is a draft and will be refined with each detector.

## Claim

If Talon is loaded **before** the attacker's kernel-level code runs, it makes a best-effort attempt to detect well-known LKM rootkit and injection techniques. It is a research and learning project, not a replacement for a production EDR.

## Assumptions

- Talon is loaded early (ideally from the initramfs or an early systemd unit) on a kernel the defender trusts at that moment.
- Kernel modules are signed and Secure Boot is enabled where the platform supports it. Unsigned-module loading is the attacker's entry point this project cares about.
- The attacker is a local, privileged user (root) trying to hide or persist using publicly documented techniques.

## In scope (planned detectors)

| Technique | Detector | Phase |
| --- | --- | --- |
| Module hidden by unlinking it from the module list (DKOM) | `module_watch` | 2 |
| Syscall table, ftrace and inline hooks | `syscall_watch` | 4 |
| ptrace and process memory injection | `proc_watch` | 5 |
| Periodic C2 beaconing | `net_watch` + daemon | 6 |

## Out of scope

- An attacker who already has arbitrary kernel code execution **before** Talon loads. Such an attacker can lie to Talon about kernel state.
- Firmware, hypervisor and hardware level threats.
- Kernel exploits that corrupt Talon's own memory or data structures.
- Non-x86-64 architectures (for now).

## Known limits and honest caveats

- **Same privilege level.** Talon runs in ring 0 like the attacker. Any attacker with root can try `rmmod talon`; Talon should raise an alarm on its own unload (planned), but cannot prevent it.
- **Load order matters.** A module that loaded and hid itself before Talon started is only visible through independent sources (kobject/sysfs, `mod_tree`, taint flags), not through Talon's own load-time baseline.
- **Detectors target techniques, not signatures.** Each detector is tested against the author's own tools and, where possible, at least one public sample with a different method, only inside an isolated VM.
- **False positives.** Legitimate software (debuggers, BPF tooling, ftrace users) overlaps with attacker behaviour. Allowlists and soak tests are part of each phase's exit criteria.

## Testing policy

Offensive tools are only run inside isolated, snapshot-able virtual machines, never on the host.
