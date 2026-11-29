# SPDX-License-Identifier: GPL-2.0-only
#
# Top level Makefile. Override the kernel build tree with:
#   make KDIR=/path/to/kernel/build

KDIR ?= /lib/modules/$(shell uname -r)/build
SRC  := $(CURDIR)/kernel

.PHONY: all modules clean load unload reload check

all: modules

modules:
	$(MAKE) -C $(KDIR) M=$(SRC) modules

clean:
	$(MAKE) -C $(KDIR) M=$(SRC) clean

# The targets below load unsigned modules into the RUNNING kernel.
# Use a disposable VM, never your main machine.
load: modules
	sudo insmod kernel/core/talon_core.ko
	sudo insmod kernel/module_watch/talon_module_watch.ko

unload:
	-sudo rmmod talon_module_watch
	-sudo rmmod talon_core

reload: unload load

check:
	sudo cat /proc/talon
	sudo cat /proc/talon_modules
	sudo dmesg | grep -E 'talon' | tail -n 10
