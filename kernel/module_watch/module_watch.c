// SPDX-License-Identifier: GPL-2.0-only
/*
 * module_watch (phase 1 skeleton). Registers a module notifier so the
 * plumbing is in place. It detects nothing yet: the shadow module list and
 * the cross-source checks arrive in phase 2.
 */
#include <linux/module.h>
#include <linux/notifier.h>
#include "talon_internal.h"

static int module_event(struct notifier_block *nb, unsigned long state,
			void *data)
{
	struct module *mod = data;

	if (state == MODULE_STATE_COMING)
		pr_debug("module coming: %s\n", mod->name);
	else if (state == MODULE_STATE_GOING)
		pr_debug("module going: %s\n", mod->name);
	return NOTIFY_DONE;
}

static struct notifier_block module_nb = {
	.notifier_call = module_event,
};

int talon_module_watch_init(void)
{
	return register_module_notifier(&module_nb);
}

void talon_module_watch_exit(void)
{
	unregister_module_notifier(&module_nb);
}
