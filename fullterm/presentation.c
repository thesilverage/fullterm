/* Copyright (C) 2026 The Silver Age.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "presentation.h"

void presentation_invalidate(Presentation *p)
{
    p->buffers[0].full = p->buffers[1].full = true;
    p->dirty = true;
}

void presentation_collect(Presentation *p, Screen *screen)
{
    if (screen->damageStart == screen->damageEnd) return;
    for (int i = 0; i < 2; ++i) {
        BufferDamage *b = &p->buffers[i];
        if (b->first == b->end || screen->damageStart < b->first)
            b->first = screen->damageStart;
        if (screen->damageEnd > b->end) b->end = screen->damageEnd;
    }
    p->dirty = true;
    screen_resetDamage(screen);
}

int presentation_acquire(const Presentation *p)
{
    if (p->dirty)
        for (int n = 0; n < 2; ++n) {
            int i = (p->next + n) % 2;
            if (!p->buffers[i].busy) return i;
        }
    return -1;
}

void presentation_commit(Presentation *p, int i)
{
    p->buffers[i] = (BufferDamage){.busy = true};
    p->next = (i + 1) % 2;
    p->dirty = false;
}
