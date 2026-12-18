# Makefile — builds AdminHook.ko against the extracted FireKernel 4.19.191 tree.
# Mirrors the FrameBlocker Makefile pattern exactly (same relative KDIR depth).
# `make` produces AdminHook.ko in this folder, `make clean` wipes it.
obj-m := AdminHook.o
KDIR := $(abspath $(CURDIR)/../../../../../../kernel/fire_kernel)
PWD  := $(shell pwd)

all:
	$(MAKE) -C $(KDIR) M=$(PWD) ARCH=arm64 CROSS_COMPILE=aarch64-linux-gnu- LOCALVERSION= modules

clean:
	$(MAKE) -C $(KDIR) M=$(PWD) clean