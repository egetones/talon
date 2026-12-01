// SPDX-License-Identifier: GPL-2.0-only
/*
 * /dev/talon: record-atomic event stream.
 *
 * - Single reader (a second open fails with EBUSY).
 * - Root only: node mode 0600 and CAP_SYS_ADMIN is checked on open.
 * - read() returns whole records only. The buffer must be at least
 *   TALON_MAX_RECORD bytes, otherwise EINVAL, so a record can never be split.
 */
#include <linux/module.h>
#include <linux/miscdevice.h>
#include <linux/fs.h>
#include <linux/poll.h>
#include <linux/slab.h>
#include <linux/uaccess.h>
#include <linux/capability.h>
#include "talon_internal.h"

static atomic_t reader_open = ATOMIC_INIT(0);

static int talon_open(struct inode *inode, struct file *file)
{
	if (!capable(CAP_SYS_ADMIN))
		return -EPERM;
	if (atomic_cmpxchg(&reader_open, 0, 1) != 0)
		return -EBUSY;
	return nonseekable_open(inode, file);
}

static int talon_release(struct inode *inode, struct file *file)
{
	atomic_set(&reader_open, 0);
	return 0;
}

static ssize_t talon_read(struct file *file, char __user *ubuf, size_t count,
			  loff_t *ppos)
{
	size_t n;
	void *kbuf;
	int ret;

	if (count < TALON_MAX_RECORD)
		return -EINVAL;
	count = TALON_MAX_RECORD;

	kbuf = kmalloc(count, GFP_KERNEL);
	if (!kbuf)
		return -ENOMEM;

	for (;;) {
		n = talon_events_pop(kbuf, count);
		if (n)
			break;
		if (file->f_flags & O_NONBLOCK) {
			ret = -EAGAIN;
			goto out;
		}
		ret = wait_event_interruptible(talon_event_wq,
					       talon_events_pending());
		if (ret)
			goto out;
	}
	ret = copy_to_user(ubuf, kbuf, n) ? -EFAULT : (int)n;
out:
	kfree(kbuf);
	return ret;
}

static __poll_t talon_poll(struct file *file, poll_table *wait)
{
	poll_wait(file, &talon_event_wq, wait);
	return talon_events_pending() ? EPOLLIN | EPOLLRDNORM : 0;
}

static const struct file_operations talon_fops = {
	.owner		= THIS_MODULE,
	.open		= talon_open,
	.release	= talon_release,
	.read		= talon_read,
	.poll		= talon_poll,
};

static struct miscdevice talon_misc = {
	.minor	= MISC_DYNAMIC_MINOR,
	.name	= "talon",
	.fops	= &talon_fops,
	.mode	= 0600,
};

int talon_chardev_init(void)
{
	return misc_register(&talon_misc);
}

void talon_chardev_exit(void)
{
	misc_deregister(&talon_misc);
}
