# Makefile — external kernel module build for Connector.c.
# Does NOT modify the kernel source tree. Builds Connector.ko in place.
# Usage:
#   make            → build Connector.ko
#   make clean      → remove build artifacts
# You MUST fill KDIR and CROSS_COMPILE with the same values your other
# working modules (SelSet.ko, FrameBlocker.ko, etc.) use.

KDIR          ?= /home/Arch/project/Admin/kernel/fire_kernel
CROSS_COMPILE ?= aarch64-linux-gnu-
ARCH          ?= arm64
obj-m         := Connector.o

all:
	$(MAKE) -C $(KDIR) M=$(CURDIR) ARCH=$(ARCH) CROSS_COMPILE=$(CROSS_COMPILE) LOCALVERSION= modules

clean:
	$(MAKE) -C $(KDIR) M=$(CURDIR) ARCH=$(ARCH) CROSS_COMPILE=$(CROSS_COMPILE) LOCALVERSION= clean

.PHONY: all clean