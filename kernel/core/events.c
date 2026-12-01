// SPDX-License-Identifier: GPL-2.0-only
/*
 * Event ring. Producers may run in atomic context (kprobe handlers), so
 * everything here is spinlock + memcpy, no allocation after init.
 *
 * When the ring is full new events are dropped and counted. The reader is
 * told about the loss with a synthesized DROPPED record that is delivered
 * before the next real record. Dropped events still consume sequence
 * numbers, so gaps in "seq" are visible as well.
 */
#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/spinlock.h>
#include <linux/wait.h>
#include <linux/ktime.h>
#include <linux/string.h>
#include "talon_internal.h"

#define RING_SLOTS	1024		/* power of two */
#define SLOT_SIZE	64
#define SLOT_PAYLOAD	(SLOT_SIZE - sizeof(struct talon_event_hdr))

struct slot {
	u8 data[SLOT_SIZE];
};

static struct slot ring[RING_SLOTS];
static unsigned int head, tail;		/* free running, masked on use */
static u64 next_seq = 1;
static u64 dropped;			/* lost since last DROPPED record */
static u64 dropped_last_seq;
static DEFINE_SPINLOCK(ring_lock);

DECLARE_WAIT_QUEUE_HEAD(talon_event_wq);

static void fill_hdr(struct talon_event_hdr *h, u16 type, u64 seq, u32 pid,
		     u32 size)
{
	h->version = TALON_EVENT_VERSION;
	h->type = type;
	h->size = size;
	h->seq = seq;
	h->ts_ns = ktime_get_boottime_ns();
	h->pid = pid;
	h->flags = 0;
}

void talon_emit(u16 type, u32 pid, const void *payload, u32 payload_len)
{
	struct talon_event_hdr *h;
	unsigned long flags;
	u32 size;

	if (WARN_ON_ONCE(payload_len > SLOT_PAYLOAD))
		return;
	size = ALIGN(sizeof(*h) + payload_len, 8);

	spin_lock_irqsave(&ring_lock, flags);
	if (head - tail >= RING_SLOTS) {
		dropped++;
		dropped_last_seq = next_seq++;
		spin_unlock_irqrestore(&ring_lock, flags);
		return;
	}
	h = (struct talon_event_hdr *)ring[head % RING_SLOTS].data;
	memset(h, 0, SLOT_SIZE);
	fill_hdr(h, type, next_seq++, pid, size);
	if (payload_len)
		memcpy((u8 *)h + sizeof(*h), payload, payload_len);
	head++;
	spin_unlock_irqrestore(&ring_lock, flags);

	wake_up_interruptible(&talon_event_wq);
}

bool talon_events_pending(void)
{
	unsigned long flags;
	bool pending;

	spin_lock_irqsave(&ring_lock, flags);
	pending = head != tail || dropped;
	spin_unlock_irqrestore(&ring_lock, flags);
	return pending;
}

size_t talon_events_pop(void *buf, size_t max)
{
	unsigned long flags;
	size_t used = 0;

	spin_lock_irqsave(&ring_lock, flags);
	for (;;) {
		struct talon_event_hdr *h;
		u32 size;

		if (dropped) {
			struct talon_event_hdr d;
			u64 count = dropped;

			size = sizeof(d) + sizeof(u64);
			if (max - used < size)
				break;
			fill_hdr(&d, TALON_EV_DROPPED, dropped_last_seq, 0,
				 size);
			memcpy((u8 *)buf + used, &d, sizeof(d));
			memcpy((u8 *)buf + used + sizeof(d), &count,
			       sizeof(count));
			used += size;
			dropped = 0;
			continue;
		}
		if (head == tail)
			break;
		h = (struct talon_event_hdr *)ring[tail % RING_SLOTS].data;
		size = h->size;
		if (max - used < size)
			break;
		memcpy((u8 *)buf + used, h, size);
		used += size;
		tail++;
	}
	spin_unlock_irqrestore(&ring_lock, flags);
	return used;
}

int talon_events_init(void)
{
	BUILD_BUG_ON(sizeof(struct talon_event_hdr) != 32);
	BUILD_BUG_ON(SLOT_SIZE % 8);
	BUILD_BUG_ON(sizeof(struct slot) != SLOT_SIZE);
	return 0;
}

void talon_events_exit(void)
{
}
