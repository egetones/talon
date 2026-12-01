// SPDX-License-Identifier: GPL-2.0-only
/*
 * kallsyms_lookup_name() is no longer exported (since 5.7). The usual
 * workaround is to register a kprobe on it and read back the address the
 * kernel resolved. Pitfalls handled here:
 *
 * - With IBT, a kprobe on a function with an endbr64 prologue may be placed
 *   at function + 4. We detect that and step back to the real entry.
 * - The result is sanity checked by resolving an exported symbol and
 *   comparing it with the address the linker gave us.
 */
#include <linux/module.h>
#include <linux/kprobes.h>
#include <linux/uaccess.h>
#include <linux/printk.h>
#include "talon_internal.h"

typedef unsigned long (*kallsyms_lookup_name_t)(const char *name);
static kallsyms_lookup_name_t lookup_fn;

#define ENDBR64_LE	0xfa1e0ff3u	/* f3 0f 1e fa */

static unsigned long probe_entry(void)
{
	struct kprobe kp = { .symbol_name = "kallsyms_lookup_name" };
	unsigned long addr;
	u32 insn;

	if (register_kprobe(&kp) < 0)
		return 0;
	addr = (unsigned long)kp.addr;
	unregister_kprobe(&kp);

	if (!copy_from_kernel_nofault(&insn, (void *)(addr - 4), sizeof(insn)) &&
	    insn == ENDBR64_LE)
		addr -= 4;
	return addr;
}

unsigned long talon_lookup_name(const char *name)
{
	return lookup_fn ? lookup_fn(name) : 0;
}

int talon_symbols_init(void)
{
	unsigned long addr = probe_entry();

	if (!addr) {
		pr_err("cannot locate kallsyms_lookup_name\n");
		return -ENOENT;
	}
	lookup_fn = (kallsyms_lookup_name_t)addr;

	if (talon_lookup_name("_printk") != (unsigned long)_printk) {
		pr_err("symbol resolver sanity check failed\n");
		lookup_fn = NULL;
		return -EINVAL;
	}
	return 0;
}
