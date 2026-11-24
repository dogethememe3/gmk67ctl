CC      ?= gcc
CFLAGS  ?= -Wall -Os
PREFIX  ?= /usr/local
DESTDIR ?=
BINDIR  = $(DESTDIR)$(PREFIX)/bin
MANDIR  = $(DESTDIR)$(PREFIX)/share/man
MAN1DIR = $(MANDIR)/man1

.PHONY: all install uninstall clean

all: gmk67ctl

gmk67ctl: gmk67ctl.c
	$(CC) $(CFLAGS) -o $@ $<

install: gmk67ctl gmk67ctl.1
	install -d $(BINDIR)
	install -m 755 gmk67ctl $(BINDIR)/gmk67ctl
	install -d $(MAN1DIR)
	install -m 644 gmk67ctl.1 $(MAN1DIR)/gmk67ctl.1

uninstall:
	rm -f $(BINDIR)/gmk67ctl
	rm -f $(MAN1DIR)/gmk67ctl.1

clean:
	rm -f gmk67ctl
