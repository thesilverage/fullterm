/* Copyright (C) 2026 The Silver Age.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef FULLTERM_SETTINGS_H
#define FULLTERM_SETTINGS_H
#include "terminal.h"

typedef struct {
    const char *font, *wide_font, *bold, *italic, *bold_italic;
    const char *shell;
    char **command;
    int width, height, cols, rows, pixels;
    bool auto_copy, show_wraps;
    TerminalOptions terminal;
} Settings;

int window_run(const Settings *settings);
#endif
