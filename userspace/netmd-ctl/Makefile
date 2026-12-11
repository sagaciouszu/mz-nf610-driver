CC ?= cc
CFLAGS ?= -O2 -Wall -Wextra -Werror
CORE := ../libnetmd-core

all: netmd-ctl

$(CORE)/libnetmd-core.a:
	$(MAKE) -C $(CORE)

netmd-ctl: netmd_ctl.c $(CORE)/netmd_core.h $(CORE)/netmd_frames.h $(CORE)/libnetmd-core.a
	$(CC) $(CFLAGS) $(shell pkg-config --cflags libusb-1.0) $(shell pkg-config --cflags libgcrypt) -I$(CORE) -o $@ $< $(CORE)/libnetmd-core.a $(shell pkg-config --libs libusb-1.0) $(shell pkg-config --libs libgcrypt)

clean:
	rm -f netmd-ctl

install: netmd-ctl
	install -D -m 0755 netmd-ctl $(DESTDIR)/usr/bin/netmd-ctl

uninstall:
	rm -f $(DESTDIR)/usr/bin/netmd-ctl

.PHONY: all clean install uninstall
