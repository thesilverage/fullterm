# Copyright (C) 2026 The Silver Age.
# SPDX-License-Identifier: GPL-3.0-or-later
# Normal builds require only a C compiler, Make, pkg-config and system libraries.
SOURCE := $(dir $(abspath $(lastword $(MAKEFILE_LIST))))
BUILD ?= $(SOURCE)build/fullterm
PREFIX ?= /usr/local
FULLTERM_VERSION ?= $(shell cat $(SOURCE)version.txt)
PKG_CONFIG ?= pkg-config
STATIC ?= 0
PACKAGES = freetype2 wayland-client xkbcommon
ifeq ($(STATIC),1)
PKG_FLAGS = --static
LDFLAGS += -static
endif
GRID_CPPFLAGS = $(shell $(PKG_CONFIG) --cflags $(PACKAGES))
CFLAGS ?= -O2
OBJECTS = $(addprefix $(BUILD)/,main.o grid.o screen.o terminal.o pty.o presentation.o keyboard.o selection.o window.o xdg-shell.o primary-selection-unstable-v1.o text-input-unstable-v3.o)

.PHONY: all install uninstall clean
all: $(BUILD)/fullterm

$(BUILD)/fullterm: $(OBJECTS)
	libs=$$($(PKG_CONFIG) $(PKG_FLAGS) --libs $(PACKAGES)) && \
		$(CC) $(LDFLAGS) -o $@ $^ $$libs $(LDLIBS)

$(BUILD)/%.o: $(SOURCE)fullterm/%.c $(wildcard $(SOURCE)fullterm/*.h) $(wildcard $(SOURCE)fullterm/protocol/*-client.h)
	mkdir -p $(BUILD)
	$(CC) $(CPPFLAGS) $(GRID_CPPFLAGS) $(CFLAGS) -std=c99 -Wall -Wextra -Wpedantic -Werror -c $< -o $@

$(BUILD)/main.o: override CPPFLAGS += -DFULLTERM_VERSION='"$(FULLTERM_VERSION)"'
$(BUILD)/main.o: $(SOURCE)version.txt

$(BUILD)/%.o: $(SOURCE)fullterm/protocol/%.c
	mkdir -p $(BUILD)
	$(CC) $(CPPFLAGS) $(GRID_CPPFLAGS) $(CFLAGS) -c $< -o $@

install: all
	install -Dm755 "$(BUILD)/fullterm" "$(DESTDIR)$(PREFIX)/bin/fullterm"

uninstall:
	rm -f "$(DESTDIR)$(PREFIX)/bin/fullterm"

clean:
	rm -f $(OBJECTS) "$(BUILD)/fullterm"

