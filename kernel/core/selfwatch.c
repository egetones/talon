// SPDX-License-Identifier: GPL-2.0-only
/*
 * Self-unload alarm. A kprobe on the delete_module syscall entry reads the
 * module name the caller passed and raises UNLOAD_ATTEMPT when it is ours.
 * This cannot prevent an unload; it only makes sure it is not silent.
 */
#include <linux/module.h>
#include <linux/kprobes.h>
#include <linux/sched.h>
#include <linux/uaccess.h>
#include <linux/string.h>
#include <asm/ptrace.h>
#include "talon_internal.h"

/* Bounded, fault-tolerant copy of a user string (no sleeping, no oops). */
static bool copy_name(char *dst, const char __user *src, size_t size)
{
	size_t i;

	for (i = 0; i < size - 1; i++) {
		if (copy_from_user_nofault(&dst[i], src + i, 1))
			return false;
		if (!dst[i])
			return true;
	}
	dst[i] = '\0';
	return true;
}

static int pre_delete_module(struct kprobe *p, struct pt_regs *regs)
{
	/* x86-64 syscall wrapper: the real arguments live in the inner regs */
	struct pt_regs *inner = (struct pt_regs *)regs->di;
	char name[MODULE_NAME_LEN];

	if (!inner)
		return 0;
	if (!copy_name(name, (const char __user *)inner->di, sizeof(name)))
		return 0;
	if (strcmp(name, KBUILD_MODNAME) == 0)
		talon_emit(TALON_EV_UNLOAD_ATTEMPT, task_tgid_nr(current),
			   NULL, 0);
	return 0;
}

static struct kprobe delete_module_kp = {
	.symbol_name	= "__x64_sys_delete_module",
	.pre_handler	= pre_delete_module,
};

int talon_selfwatch_init(void)
{
	int ret = register_kprobe(&delete_module_kp);

	if (ret)
		pr_err("selfwatch: kprobe failed: %d\n", ret);
	return ret;
}

void talon_selfwatch_exit(void)
{
	unregister_kprobe(&delete_module_kp);
}
