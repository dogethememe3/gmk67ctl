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
PREFIX  ?= /usr/local
DESTDIR ?=
BINDIR  = $(DESTDIR)$(PREFIX)/bin
MANDIR  = $(DESTDIR)$(PREFIX)/share/man
MAN1DIR = $(MANDIR)/man1
SHARE   = $(DESTDIR)$(PREFIX)/share
BASHDIR = $(SHARE)/bash-completion/completions
ZSHDIR  = $(SHARE)/zsh/site-functions
FISHDIR = $(SHARE)/fish/vendor_completions.d

# Only install completions for shells that are actually present.
HAVE_BASH := $(shell command -v bash 2>/dev/null)
HAVE_ZSH  := $(shell command -v zsh 2>/dev/null)
HAVE_FISH := $(shell command -v fish 2>/dev/null)

.PHONY: all install uninstall clean

all: gmk67ctl

SRCDIR = src
SRCS   = $(wildcard $(SRCDIR)/*.c)

gmk67ctl: $(SRCS)
	$(CC) $(CFLAGS) $(UNINIT_CFLAGS) $(HARDEN_CFLAGS) -o $@ $(SRCS) $(LDFLAGS) $(HARDEN_LDFLAGS)

install: gmk67ctl gmk67ctl.1
	install -d $(BINDIR)
	install -m 755 gmk67ctl $(BINDIR)/gmk67ctl
	install -d $(MAN1DIR)
	install -m 644 gmk67ctl.1 $(MAN1DIR)/gmk67ctl.1
	@if [ -n "$(HAVE_BASH)" ]; then \
		install -d $(BASHDIR) && install -m 644 completions/bash/gmk67ctl $(BASHDIR)/gmk67ctl; \
	fi
	@if [ -n "$(HAVE_ZSH)" ]; then \
		install -d $(ZSHDIR) && install -m 644 completions/zsh/_gmk67ctl $(ZSHDIR)/_gmk67ctl; \
	fi
	@if [ -n "$(HAVE_FISH)" ]; then \
		install -d $(FISHDIR) && install -m 644 completions/fish/gmk67ctl.fish $(FISHDIR)/gmk67ctl.fish; \
	fi

uninstall:
	rm -f $(BINDIR)/gmk67ctl
	rm -f $(MAN1DIR)/gmk67ctl.1
	rm -f $(BASHDIR)/gmk67ctl
	rm -f $(ZSHDIR)/_gmk67ctl
	rm -f $(FISHDIR)/gmk67ctl.fish

clean:
	rm -f gmk67ctl
