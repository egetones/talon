// SPDX-License-Identifier: GPL-2.0-only
/*
 * talon_module_watch.c - EXPERIMENTAL: raw walk of the kernel module list
 *
 * STATUS: this module does not detect anything yet. It dumps the names of
 * the loaded modules to /proc/talon_modules. Real hidden-module detection
 * is phase 2, see docs/ROADMAP.md.
 *
 * WHAT IT DOES
 *   Walks the kernel's internal "modules" list (struct list_head) with
 *   list_for_each_entry() and reports every module name. This bypasses the
 *   procfs layer (the /proc/modules seq_file handler), so it can notice
 *   tampering with that layer (userspace or VFS level hooks).
 *
 * KNOWN LIMITATION (IMPORTANT)
 *   Classic DKOM rootkits remove the module from this very list with
 *   list_del(&mod->list). /proc/modules and this module read the same list,
 *   so after such an unlink neither shows the module and there is NO
 *   difference to detect. Detecting that needs an independent second source
 *   (a shadow list fed by the module notifier, kobject/sysfs, mod_tree).
 *   That is the phase 2 design, see docs/THREAT-MODEL.md.
 *
 * KNOWN ISSUES (tracked for later phases)
 *   FIXME(phase-1): the resolved "modules" address is not sanity checked.
 *   FIXME(phase-2): the list is walked without holding module_mutex (or an
 *                   RCU-sched read side), which can crash on concurrent
 *                   insmod/rmmod. module_mutex is not exported, so it has
 *                   to be resolved through kallsyms as well.
 *
 * TECHNICAL NOTE - kallsyms_lookup_name:
 *   Since Linux 5.7 kallsyms_lookup_name() is no longer exported to
 *   modules. Its address is found with the well known kprobe trick:
 *   register a kprobe on the symbol, read kp.addr, unregister it again.
 */

#define pr_fmt(fmt) KBUILD_MODNAME ": " fmt

#include <linux/module.h>
#include <linux/init.h>
#include <linux/proc_fs.h>
#include <linux/seq_file.h>
#include <linux/kprobes.h>
#include <linux/list.h>

#define TALON_MODULES_PROC "talon_modules"

typedef unsigned long (*kallsyms_lookup_name_t)(const char *name);
static kallsyms_lookup_name_t talon_kallsyms_lookup_name;

static struct kprobe talon_kp = {
	.symbol_name = "kallsyms_lookup_name",
};

static struct list_head *talon_modules_head;
static struct proc_dir_entry *talon_modules_proc_entry;

/* Resolve the address of kallsyms_lookup_name() through a kprobe. */
static int talon_resolve_kallsyms(void)
{
	int ret;

	ret = register_kprobe(&talon_kp);
	if (ret < 0) {
		pr_err("kprobe registration failed (%d)\n", ret);
		return ret;
	}

	talon_kallsyms_lookup_name =
		(kallsyms_lookup_name_t)talon_kp.addr;
	unregister_kprobe(&talon_kp);

	if (!talon_kallsyms_lookup_name) {
		pr_err("could not resolve kallsyms_lookup_name\n");
		return -ENOENT;
	}

	return 0;
}

/* Find the "modules" list head. */
static int talon_resolve_modules_list(void)
{
	unsigned long addr;

	addr = talon_kallsyms_lookup_name("modules");
	if (!addr) {
		pr_err("symbol 'modules' not found (CONFIG_KALLSYMS_ALL may be disabled)\n");
		return -ENOENT;
	}

	talon_modules_head = (struct list_head *)addr;
	pr_info("module list resolved\n");
	return 0;
}

/* /proc/talon_modules: dump the raw module list. */
static int talon_modules_show(struct seq_file *m, void *v)
{
	struct module *mod;
	int count = 0;

	if (!talon_modules_head) {
		seq_puts(m, "talon: module list not resolved\n");
		return 0;
	}

	list_for_each_entry(mod, talon_modules_head, list) {
		seq_printf(m, "%s\n", mod->name);
		count++;
	}

	seq_printf(m, "# total: %d modules (talon raw walk)\n", count);
	return 0;
}

static int __init talon_module_watch_init(void)
{
	int ret;

	ret = talon_resolve_kallsyms();
	if (ret)
		return ret;

	ret = talon_resolve_modules_list();
	if (ret)
		return ret;

	/* Root-only: security tooling output must not be world-readable. */
	talon_modules_proc_entry = proc_create_single(TALON_MODULES_PROC,
						      0400, NULL,
						      talon_modules_show);
	if (!talon_modules_proc_entry) {
		pr_err("failed to create /proc/%s\n", TALON_MODULES_PROC);
		return -ENOMEM;
	}

	pr_info("loaded, /proc/%s ready\n", TALON_MODULES_PROC);
	return 0;
}

static void __exit talon_module_watch_exit(void)
{
	proc_remove(talon_modules_proc_entry);
	pr_info("unloaded\n");
}

module_init(talon_module_watch_init);
module_exit(talon_module_watch_exit);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("egetones");
MODULE_DESCRIPTION("Talon EDR - module_watch (EXPERIMENTAL raw module list walk)");
MODULE_VERSION("0.1.0-dev");
