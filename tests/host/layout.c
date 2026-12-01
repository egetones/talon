// SPDX-License-Identifier: GPL-2.0-only
/* Prints the wire layout of talon_event_hdr as JSON, compiled on the host. */
#include <stddef.h>
#include <stdio.h>
#include <talon_event.h>

int main(void)
{
	printf("{\"size\": %zu, \"version\": %zu, \"type\": %zu, \"rec_size\": %zu, "
	       "\"seq\": %zu, \"ts_ns\": %zu, \"pid\": %zu, \"flags\": %zu, "
	       "\"max_record\": %d, \"event_version\": %d}\n",
	       sizeof(struct talon_event_hdr),
	       offsetof(struct talon_event_hdr, version),
	       offsetof(struct talon_event_hdr, type),
	       offsetof(struct talon_event_hdr, size),
	       offsetof(struct talon_event_hdr, seq),
	       offsetof(struct talon_event_hdr, ts_ns),
	       offsetof(struct talon_event_hdr, pid),
	       offsetof(struct talon_event_hdr, flags),
	       TALON_MAX_RECORD, TALON_EVENT_VERSION);
	return 0;
}
