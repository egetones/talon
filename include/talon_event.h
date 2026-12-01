/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * Talon event record format (wire format of /dev/talon).
 *
 * All integers are little-endian (x86-64 only for now). Every record is a
 * fixed 32-byte header followed by a type specific payload. The first 8 bytes
 * (version, type, size) keep this exact layout in every future version so a
 * reader can always skip a record it does not understand using "size".
 */
#ifndef TALON_EVENT_H
#define TALON_EVENT_H

#include <linux/types.h>

#define TALON_EVENT_VERSION	1
#define TALON_MAX_RECORD	4096	/* a read buffer must be at least this big */

enum talon_event_type {
	TALON_EV_LOADED		= 1,	/* payload: none */
	TALON_EV_UNLOAD_ATTEMPT	= 2,	/* payload: none, pid = caller tgid */
	TALON_EV_DROPPED	= 3,	/* payload: u64 count of lost events */
};

struct talon_event_hdr {
	__u16 version;
	__u16 type;
	__u32 size;	/* header + payload, multiple of 8, >= 32 */
	__u64 seq;
	__u64 ts_ns;	/* nanoseconds since boot */
	__u32 pid;	/* tgid that triggered the event, 0 if none */
	__u32 flags;
};

#endif /* TALON_EVENT_H */
