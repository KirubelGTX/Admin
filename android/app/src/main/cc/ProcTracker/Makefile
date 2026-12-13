# Makefile — builds ProcTracker.ko against the extracted 4.19.191 source tree.
# Source file is Main.c but the module name is ProcTracker, so we use -objs.
obj-m := ProcTracker.o
ProcTracker-objs := Main.o

KDIR := $(abspath $(CURDIR)/../../../../../../kernel/fire_kernel)
PWD  := $(shell pwd)

all:
	$(MAKE) -C $(KDIR) M=$(PWD) ARCH=arm64 CROSS_COMPILE=aarch64-linux-gnu- LOCALVERSION= modules

clean:
	$(MAKE) -C $(KDIR) M=$(PWD) clean