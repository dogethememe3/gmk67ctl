ifeq ($(origin CC),default)
CC      = gcc
endif
CFLAGS  ?= -Wall -Wextra -O2
# Reads of uninitialized variables are undefined behavior.  -Wall already
# warns about them (-Wuninitialized, -Wmaybe-uninitialized at -O1+), but only
# as warnings; make them hard build errors so a build never ships with one.
UNINIT_CFLAGS   = -Werror=uninitialized -Werror=maybe-uninitialized
HARDEN_CFLAGS  = -fstack-protector-strong -fstack-clash-protection -fcf-protection \
                -D_FORTIFY_SOURCE=2 -fPIE \
                -ftrivial-auto-var-init=pattern
HARDEN_LDFLAGS = -pie -Wl,-z,relro -Wl,-z,now
# The test binary is built with sanitizers so the unit tests catch
# buffer overflows and undefined behavior instead of only the binary.
TEST_CFLAGS  = -fsanitize=address,undefined
PREFIX  ?= /usr/local
DESTDIR ?=
BINDIR  = $(DESTDIR)$(PREFIX)/bin
MANDIR  = $(DESTDIR)$(PREFIX)/share/man
MAN1DIR = $(MANDIR)/man1
SHARE   = $(DESTDIR)$(PREFIX)/share
BASHDIR = $(SHARE)/bash-completion/completions
ZSHDIR  = $(SHARE)/zsh/site-functions
FISHDIR = $(SHARE)/fish/vendor_completions.d

.PHONY: all test install uninstall clean

all: gmk67ctl

SRCDIR = src
SRCS   = $(wildcard $(SRCDIR)/*.c)

gmk67ctl: $(SRCS) $(SRCDIR)/gmk67ctl.h
	$(CC) $(CFLAGS) $(UNINIT_CFLAGS) $(HARDEN_CFLAGS) -o $@ $(SRCS) $(LDFLAGS) $(HARDEN_LDFLAGS)

# Unit tests for the pure-logic modules (no keyboard needed). The test file
# includes the source modules directly so their static functions are visible;
# the hardware functions they reference are stubbed out.
gmk67ctl-test: tests/test.c $(SRCS) $(SRCDIR)/gmk67ctl.h
	$(CC) $(CFLAGS) $(UNINIT_CFLAGS) $(HARDEN_CFLAGS) $(TEST_CFLAGS) -I$(SRCDIR) -o $@ tests/test.c

test: gmk67ctl-test
	./gmk67ctl-test

install: gmk67ctl gmk67ctl.1
	install -d $(BINDIR)
	install -m 755 gmk67ctl $(BINDIR)/gmk67ctl
	install -d $(MAN1DIR)
	install -m 644 gmk67ctl.1 $(MAN1DIR)/gmk67ctl.1
	install -d $(BASHDIR) && install -m 644 completions/bash/gmk67ctl $(BASHDIR)/gmk67ctl
	install -d $(ZSHDIR) && install -m 644 completions/zsh/_gmk67ctl $(ZSHDIR)/_gmk67ctl
	install -d $(FISHDIR) && install -m 644 completions/fish/gmk67ctl.fish $(FISHDIR)/gmk67ctl.fish

uninstall:
	rm -f $(BINDIR)/gmk67ctl
	rm -f $(MAN1DIR)/gmk67ctl.1
	rm -f $(BASHDIR)/gmk67ctl
	rm -f $(ZSHDIR)/_gmk67ctl
	rm -f $(FISHDIR)/gmk67ctl.fish

clean:
	rm -f gmk67ctl
