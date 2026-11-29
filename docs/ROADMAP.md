# Talon Roadmap

Phases are ordered by dependency, not by calendar. A phase is closed only when its gate is met.

| Phase | Scope | Gate (exit criteria) |
| --- | --- | --- |
| 0 - Rescue | Building repo, honest README, GPL-2.0-only, threat model draft, CI | `make` and CI are green |
| 1 - Foundation | Single `talon.ko`, `/dev/talon` event channel with a versioned record, symbol resolver with sanity checks, self-unload alarm | Load, read an event, unload cleanly |
| 2 - module_watch | Shadow module list fed by the module notifier, cross-source checks (kobject, `mod_tree`, taint) | Titan-Rootkit is detected; 24 h soak with zero false positives |
| 3 - Daemon and CLI | Python reader first, then `talond` and a CLI; JSON log, rule engine | Every alarm can be reproduced from the log |
| 4 - Syscall and hooks | Table, ftrace and inline hook detection | Hook PoC and the Titan-Rootkit method raise alarms |
| 5 - proc_watch | ptrace, process memory writes, RWX scan | Needle raises alarms; gdb and strace stay quiet |
| 6 - net_watch | Netfilter events, beacon scoring in userspace | Vortex-C2 beacon is scored |
| 7 - Release | v0.1.0, demo, docs, VM-based CI | End-to-end demo on a clean install |

## Definition of done for every detector

1. Documented in `docs/DETECTION.md`: what, how, limits, known bypasses.
2. An attack-to-alarm test exists, including at least one public sample with a different method.
3. A 24 h soak run shows no false positives.
4. No KASAN or lockdep warnings on a debug kernel.
5. The README status table is up to date.

## Later (optional)

Rewrite one detector (for example `net_watch`) with eBPF and compare it with the LKM version. Rust for the userspace daemon once the event format is stable.
