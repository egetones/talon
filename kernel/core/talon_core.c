// SPDX-License-Identifier: GPL-2.0-only
/*
 * talon_core.c - Talon core module (phase 0 skeleton)
 *
 * Currently provides module load/unload and a root-only /proc/talon
 * liveness endpoint. The event channel (/dev/talon) arrives in phase 1,
 * see docs/ROADMAP.md.
 */

#define pr_fmt(fmt) KBUILD_MODNAME ": " fmt

#include <linux/module.h>
#include <linux/init.h>
#include <linux/proc_fs.h>
#include <linux/seq_file.h>

#define TALON_VERSION   "0.1.0-dev"
#define TALON_PROC_NAME "talon"

static struct proc_dir_entry *talon_proc_entry;

static int talon_proc_show(struct seq_file *m, void *v)
{
	seq_puts(m, "talon: alive\n");
	seq_puts(m, "version: " TALON_VERSION "\n");
	return 0;
}

static int __init talon_init(void)
{
	/* Root-only: security tooling output must not be world-readable. */
	talon_proc_entry = proc_create_single(TALON_PROC_NAME, 0400, NULL,
					      talon_proc_show);
	if (!talon_proc_entry) {
		pr_err("failed to create /proc/%s\n", TALON_PROC_NAME);
		return -ENOMEM;
	}

	pr_info("loaded, /proc/%s ready\n", TALON_PROC_NAME);
	return 0;
}

static void __exit talon_exit(void)
{
	proc_remove(talon_proc_entry);
	pr_info("unloaded\n");
}

module_init(talon_init);
module_exit(talon_exit);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("egetones");
MODULE_DESCRIPTION("Talon EDR - core module (phase 0 skeleton)");
MODULE_VERSION(TALON_VERSION);
