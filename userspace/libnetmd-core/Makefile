CC ?= cc
CFLAGS ?= -O2 -Wall -Wextra -Werror -fPIC
LIB := libnetmd-core

all: $(LIB).a $(LIB).so

netmd_core.o: netmd_core.c netmd_core.h netmd_frames.h
	$(CC) $(CFLAGS) $(shell pkg-config --cflags libusb-1.0) -c $< -o $@

netmd_frames.o: netmd_frames.c netmd_frames.h
	$(CC) $(CFLAGS) -c $< -o $@

netmd_secure.o: netmd_secure.c netmd_secure.h
	$(CC) $(CFLAGS) $(shell pkg-config --cflags libgcrypt) -c $< -o $@

$(LIB).a: netmd_core.o netmd_frames.o netmd_secure.o
	ar rcs $@ $^

$(LIB).so: netmd_core.o netmd_frames.o netmd_secure.o
	$(CC) -shared -o $@ $^ $(shell pkg-config --libs libusb-1.0) $(shell pkg-config --libs libgcrypt)

clean:
	rm -f *.o *.a *.so

install: all
	install -D -m 0644 $(LIB).a $(DESTDIR)/usr/lib/$(LIB).a
	install -D -m 0755 $(LIB).so $(DESTDIR)/usr/lib/$(LIB).so
	install -D -m 0644 netmd_core.h $(DESTDIR)/usr/include/netmd_core.h
	install -D -m 0644 netmd_frames.h $(DESTDIR)/usr/include/netmd_frames.h
	install -D -m 0644 netmd_secure.h $(DESTDIR)/usr/include/netmd_secure.h

uninstall:
	rm -f $(DESTDIR)/usr/lib/$(LIB).a $(DESTDIR)/usr/lib/$(LIB).so
	rm -f $(DESTDIR)/usr/include/netmd_core.h $(DESTDIR)/usr/include/netmd_frames.h $(DESTDIR)/usr/include/netmd_secure.h

.PHONY: all clean install uninstall
