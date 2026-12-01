# SPDX-License-Identifier: GPL-2.0-only
#
# Top level Makefile. Override the kernel build tree with:
#   make KDIR=/path/to/kernel/build

KDIR ?= /lib/modules/$(shell uname -r)/build
SRC  := $(CURDIR)/kernel

.PHONY: all modules clean load unload reload check test

all: modules

modules:
	$(MAKE) -C $(KDIR) M=$(SRC) modules

clean:
	$(MAKE) -C $(KDIR) M=$(SRC) clean

test:
	python3 -m unittest discover -s tools/tests -v
	sh tests/host/check.sh

# DKMS targets. Typical order: link, add, build, install. Use dkms-remove
# to unregister the module.
.PHONY: dkms-link dkms-add dkms-build dkms-install dkms-remove

dkms-link:
	sudo ln -sfn $(CURDIR) /usr/src/talon-0.0.1

dkms-add:
	sudo dkms add -m talon -v 0.0.1

dkms-build:
	sudo dkms build -m talon -v 0.0.1

dkms-install:
	sudo dkms install -m talon -v 0.0.1

dkms-remove:
	sudo dkms remove -m talon -v 0.0.1 --all

# The targets below load an unsigned module into the RUNNING kernel.
# Use a disposable VM, never your main machine.
load: modules
	sudo insmod kernel/talon.ko

unload:
	-sudo rmmod talon

reload: unload load

check:
	sudo dmesg | grep -E 'talon' | tail -n 10
	@echo "read events with: sudo python3 tools/talon_read.py"
