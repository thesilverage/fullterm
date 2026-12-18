/* Copyright (C) 2026 The Silver Age.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef FULLTERM_PRESENTATION_H
#define FULLTERM_PRESENTATION_H
#include "screen.h"

typedef struct {
    int first, end;
    bool full, busy;
} BufferDamage;
typedef struct {
    BufferDamage buffers[2];
    bool dirty; /* Surface state relative to the last commit. */
    int next;
} Presentation;

void presentation_invalidate(Presentation *p);
void presentation_collect(Presentation *p, Screen *screen);
int presentation_acquire(const Presentation *p);
void presentation_commit(Presentation *p, int i);
#endif
