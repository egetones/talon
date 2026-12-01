// SPDX-License-Identifier: GPL-2.0-only
#include <linux/module.h>
#include <linux/init.h>
#include "talon_internal.h"

static int __init talon_init(void)
{
	int ret;

	ret = talon_events_init();
	if (ret)
		return ret;
	ret = talon_symbols_init();
	if (ret)
		goto err_events;
	ret = talon_chardev_init();
	if (ret)
		goto err_events;
	ret = talon_selfwatch_init();
	if (ret)
		goto err_chardev;
	ret = talon_module_watch_init();
	if (ret)
		goto err_selfwatch;

	talon_emit(TALON_EV_LOADED, 0, NULL, 0);
	pr_info("loaded, event channel is /dev/talon\n");
	return 0;

err_selfwatch:
	talon_selfwatch_exit();
err_chardev:
	talon_chardev_exit();
err_events:
	talon_events_exit();
	return ret;
}

static void __exit talon_exit(void)
{
	talon_module_watch_exit();
	talon_selfwatch_exit();
	talon_chardev_exit();
	talon_events_exit();
	pr_info("unloaded\n");
}

module_init(talon_init);
module_exit(talon_exit);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("egetones");
MODULE_DESCRIPTION("Talon: experimental defensive kernel-level mini EDR");
