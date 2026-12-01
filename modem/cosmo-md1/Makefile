# SPDX-License-Identifier: GPL-2.0-only
# Out-of-tree build of the experimental cosmo-md1 module.
#   make KDIR=/path/to/linux-6.18-build ARCH=arm64 CROSS_COMPILE=aarch64-linux-gnu-
# KDIR must be a configured and prepared 6.18 tree (or its O= build dir).

obj-m := cosmo-md1.o

KDIR ?= /lib/modules/$(shell uname -r)/build
PWD := $(shell pwd)

all:
	$(MAKE) -C $(KDIR) M=$(PWD) W=1 modules

clean:
	$(MAKE) -C $(KDIR) M=$(PWD) clean

.PHONY: all clean
