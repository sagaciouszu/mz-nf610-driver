KVER ?= $(shell uname -r)

.PHONY: all kmod-raw kmod-sysfs userspace gui clean install uninstall

all: kmod-raw kmod-sysfs userspace

kmod-raw:
	$(MAKE) -C kernel/netmd-raw

kmod-sysfs:
	$(MAKE) -C kernel/netmd-sysfs

userspace:
	$(MAKE) -C userspace/libnetmd-core
	$(MAKE) -C userspace/netmd-ctl

gui:
	cmake -S userspace/netmd-gui -B userspace/netmd-gui/build
	cmake --build userspace/netmd-gui/build

install: all
	$(MAKE) -C kernel/netmd-raw install
	$(MAKE) -C kernel/netmd-sysfs install
	$(MAKE) -C userspace/libnetmd-core install
	install -D -m 0755 userspace/netmd-ctl/netmd-ctl $(DESTDIR)/usr/bin/netmd-ctl
	install -D -m 0644 udev/99-netmd.rules $(DESTDIR)/etc/udev/rules.d/99-netmd.rules
	@if [ -z "$(DESTDIR)" ] && command -v depmod >/dev/null; then depmod -a $(KVER); fi

uninstall:
	$(MAKE) -C kernel/netmd-raw uninstall
	$(MAKE) -C kernel/netmd-sysfs uninstall
	$(MAKE) -C userspace/libnetmd-core uninstall
	rm -f $(DESTDIR)/usr/bin/netmd-ctl
	rm -f $(DESTDIR)/etc/udev/rules.d/99-netmd.rules

clean:
	-$(MAKE) -C kernel/netmd-raw clean
	-$(MAKE) -C kernel/netmd-sysfs clean
	-$(MAKE) -C userspace/libnetmd-core clean
	-$(MAKE) -C userspace/netmd-ctl clean
