/* Copyright (C) 2026 The Silver Age.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef FULLTERM_KEYBOARD_H
#define FULLTERM_KEYBOARD_H
#include "terminal.h"
#include <xkbcommon/xkbcommon.h>

bool keyboard_press(Terminal *t, struct xkb_state *state, xkb_keycode_t code);
#endif
