PREFIX ?= /usr/local

all:
	cc -o nob nob.c
	./nob

install: all
	mkdir -p $(PREFIX)/bin $(PREFIX)/lib
	install -m 0755 build/sym $(PREFIX)/bin/sym
	install -m 0755 build/symc $(PREFIX)/bin/symc
	install -m 0644 build/libsymruntime.a $(PREFIX)/lib/libsymruntime.a

uninstall:
	rm -f $(PREFIX)/bin/sym $(PREFIX)/bin/symc $(PREFIX)/lib/libsymruntime.a

.PHONY: all install uninstall
