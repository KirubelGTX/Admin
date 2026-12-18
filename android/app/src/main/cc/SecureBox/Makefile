# Makefile — builds Main.ko (SecureBox) against the extracted 4.19.191 source tree.
obj-m := SecureBox.o
SecureBox-objs := Main.o Crypto.o
KDIR := $(abspath $(CURDIR)/../../../../../../kernel/fire_kernel)
PWD  := $(shell pwd)

all:
	$(MAKE) -C $(KDIR) M=$(PWD) ARCH=arm64 CROSS_COMPILE=aarch64-linux-gnu- LOCALVERSION= modules

clean:
	$(MAKE) -C $(KDIR) M=$(PWD) clean