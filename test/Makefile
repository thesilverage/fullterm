# Copyright (C) 2026 The Silver Age.
# SPDX-License-Identifier: GPL-3.0-or-later
include $(dir $(abspath $(lastword $(MAKEFILE_LIST))))../Makefile
.DEFAULT_GOAL := all-tests

.PHONY: all-tests
all-tests: core render-check live-check

# The core test executables build with the C/POSIX system headers alone.
CORE_SOURCES = $(addprefix $(SOURCE)fullterm/,screen.c terminal.c pty.c)
CORE_HEADERS = $(addprefix $(SOURCE)fullterm/,screen.h terminal.h pty.h)
CORE_WARNINGS = -std=c99 -Wall -Wextra -Wpedantic -Werror

.PHONY: core
core: $(BUILD)/capture $(BUILD)/core-check

$(BUILD)/capture: $(CORE_SOURCES) $(CORE_HEADERS) $(SOURCE)test/core/capture.c
	mkdir -p $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(CORE_WARNINGS) -I$(SOURCE)fullterm $(LDFLAGS) $(CORE_SOURCES) $(SOURCE)test/core/capture.c -o $@

$(BUILD)/core-check: $(CORE_SOURCES) $(CORE_HEADERS) $(SOURCE)test/core/check.c
	mkdir -p $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(CORE_WARNINGS) -I$(SOURCE)fullterm $(LDFLAGS) $(CORE_SOURCES) $(SOURCE)test/core/check.c -o $@

.PHONY: render-check
render-check: $(BUILD)/render-check

$(BUILD)/render-check: $(CORE_SOURCES) $(CORE_HEADERS) $(SOURCE)fullterm/grid.c $(SOURCE)fullterm/grid.h $(SOURCE)test/render/check.c
	mkdir -p $(BUILD)
	$(CC) $(CPPFLAGS) $(GRID_CPPFLAGS) $(CFLAGS) $(CORE_WARNINGS) -I$(SOURCE)fullterm $(LDFLAGS) $(CORE_SOURCES) $(SOURCE)fullterm/grid.c $(SOURCE)test/render/check.c -o $@ $(shell $(PKG_CONFIG) $(PKG_FLAGS) --libs freetype2)

.PHONY: live-check
live-check: $(BUILD)/live-check $(BUILD)/live-type $(BUILD)/live-pointer $(BUILD)/live-ime

$(BUILD)/live-check: $(CORE_SOURCES) $(CORE_HEADERS) $(SOURCE)fullterm/grid.c $(SOURCE)fullterm/grid.h $(SOURCE)fullterm/presentation.c $(SOURCE)fullterm/presentation.h $(SOURCE)fullterm/keyboard.c $(SOURCE)fullterm/keyboard.h $(SOURCE)test/live/check.c \
	$(SOURCE)fullterm/selection.c $(SOURCE)fullterm/selection.h $(SOURCE)fullterm/protocol/primary-selection-unstable-v1-client.h $(BUILD)/primary-selection-unstable-v1.o
	mkdir -p $(BUILD)
	$(CC) $(CPPFLAGS) $(GRID_CPPFLAGS) $(CFLAGS) $(CORE_WARNINGS) -I$(SOURCE)fullterm $(LDFLAGS) $(filter %.c %.o,$^) -o $@ $(shell $(PKG_CONFIG) $(PKG_FLAGS) --libs $(PACKAGES))

$(BUILD)/live-type: $(SOURCE)test/live/type.c
	mkdir -p $(BUILD)
	$(CC) $(CPPFLAGS) $(GRID_CPPFLAGS) $(CFLAGS) $(CORE_WARNINGS) $(LDFLAGS) $< -o $@ $(shell $(PKG_CONFIG) --libs wayland-client xkbcommon)


$(BUILD)/live-pointer: $(SOURCE)test/live/pointer.c
	mkdir -p $(BUILD)
	$(CC) $(CPPFLAGS) $(GRID_CPPFLAGS) $(CFLAGS) $(CORE_WARNINGS) $(LDFLAGS) $< -o $@ $(shell $(PKG_CONFIG) --libs wayland-client)


$(BUILD)/live-ime: $(SOURCE)test/live/ime.c
	mkdir -p $(BUILD)
	$(CC) $(CPPFLAGS) $(GRID_CPPFLAGS) $(CFLAGS) $(CORE_WARNINGS) $(LDFLAGS) $< -o $@ $(shell $(PKG_CONFIG) --libs wayland-client)
