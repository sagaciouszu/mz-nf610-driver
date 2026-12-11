obj-m := netmd_raw.o
ccflags-y := -I$(src) -I$(src)/../../include -Wall

KDIR ?= /lib/modules/$(shell uname -r)/build

all:
	$(MAKE) -C $(KDIR) M=$(CURDIR) modules

clean:
	$(MAKE) -C $(KDIR) M=$(CURDIR) clean

install: all
	install -D -m 0644 netmd_raw.ko $(DESTDIR)/lib/modules/$(shell uname -r)/updates/netmd_raw.ko

uninstall:
	rm -f $(DESTDIR)/lib/modules/$(shell uname -r)/updates/netmd_raw.ko
