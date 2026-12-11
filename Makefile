KVER ?= $(shell uname -r)

.PHONY: all kmod-raw kmod-sysfs userspace clean install uninstall

all: kmod-raw kmod-sysfs userspace

kmod-raw:
	$(MAKE) -C kernel/netmd-raw

kmod-sysfs:
	$(MAKE) -C kernel/netmd-sysfs

userspace:
	$(MAKE) -C userspace/libnetmd-core
	$(MAKE) -C userspace/netmd-ctl

install: all
	$(MAKE) -C kernel/netmd-raw install
	$(MAKE) -C kernel/netmd-sysfs install
	install -D -m 0755 userspace/netmd-ctl/netmd-ctl $(DESTDIR)/usr/bin/netmd-ctl

uninstall:
	$(MAKE) -C kernel/netmd-raw uninstall
	$(MAKE) -C kernel/netmd-sysfs uninstall
	rm -f $(DESTDIR)/usr/bin/netmd-ctl

clean:
	-$(MAKE) -C kernel/netmd-raw clean
	-$(MAKE) -C kernel/netmd-sysfs clean
	-$(MAKE) -C userspace/libnetmd-core clean
	-$(MAKE) -C userspace/netmd-ctl clean
