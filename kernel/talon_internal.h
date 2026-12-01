/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef TALON_INTERNAL_H
#define TALON_INTERNAL_H

#include <linux/types.h>
#include <talon_event.h>

#undef pr_fmt
#define pr_fmt(fmt) "talon: " fmt

/* events.c: in-kernel ring of event records */
int  talon_events_init(void);
void talon_events_exit(void);
/* Safe in any context (including kprobe handlers). Never sleeps. */
void talon_emit(u16 type, u32 pid, const void *payload, u32 payload_len);
/* Copy whole records into buf (kernel memory). Returns bytes, 0 if empty. */
size_t talon_events_pop(void *buf, size_t max);
bool talon_events_pending(void);
extern wait_queue_head_t talon_event_wq;

/* chardev.c: /dev/talon */
int  talon_chardev_init(void);
void talon_chardev_exit(void);

/* symbols.c: kallsyms_lookup_name resolver (not exported since 5.7) */
int  talon_symbols_init(void);
unsigned long talon_lookup_name(const char *name);

/* selfwatch.c: alarm when someone tries to unload talon */
int  talon_selfwatch_init(void);
void talon_selfwatch_exit(void);

/* module_watch/: module notifier (shadow list arrives in phase 2) */
int  talon_module_watch_init(void);
void talon_module_watch_exit(void);

#endif /* TALON_INTERNAL_H */
