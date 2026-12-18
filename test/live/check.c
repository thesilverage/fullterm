/* Copyright (C) 2026 The Silver Age.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "grid.h"
#include "keyboard.h"
#include "presentation.h"
#include "selection.h"
#include <assert.h>
#include <locale.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static void feed(Terminal *t, const char *s)
{
    terminal_feed(t, (const unsigned char *)s, strlen(s));
}

static void repaint(Presentation *p, int i, Terminal *t, struct font *font,
                    uint32_t *pixels, uint32_t *expected)
{
    assert(presentation_acquire(p) == i);
    BufferDamage b = p->buffers[i];
    int w = t->winPx, h = t->winPy;
    screen_draw_rows(font, t->cf, pixels, w, h, w, t->opts.border,
                     t->opts.bg, t->opts.opacity, false, b.first, b.end, b.full);
    screen_draw(font, t->cf, expected, w, h, w, t->opts.border,
                t->opts.bg, t->opts.opacity, false);
    assert(!memcmp(pixels, expected, (size_t)w * h * 4));
    presentation_commit(p, i);
    assert(!p->dirty && p->buffers[i].busy && !p->buffers[i].full &&
           p->buffers[i].first == p->buffers[i].end);
}

static void test_buffers(const char *path)
{
    struct font *font = font_open(path, NULL, 16);
    assert(font);
    int gx = font_width(font), gy = font_height(font);
    int w = 20 * gx + 7, h = 8 * gy + 5;
    size_t bytes = (size_t)w * h * 4;
    uint32_t *a = malloc(bytes), *b = malloc(bytes), *expected = malloc(bytes);
    assert(a && b && expected);
    Terminal t;
    TerminalOptions opts = terminal_defaults();
    opts.border = 2; opts.opacity = 128; opts.bg = 0x204080;
    assert(terminal_init(&t, gx, gy, w, h, -1, opts));
    Presentation p = {0};
    presentation_invalidate(&p);
    feed(&t, "\033[?25lA");
    presentation_collect(&p, t.cf);
    repaint(&p, 0, &t, font, a, expected);
    feed(&t, "\033[3;1HB");
    presentation_collect(&p, t.cf);
    repaint(&p, 1, &t, font, b, expected);
    feed(&t, "\033[6;1HC");
    presentation_collect(&p, t.cf);
    assert(presentation_acquire(&p) == -1);
    p.buffers[0].busy = false;
    assert(!p.buffers[0].full && p.buffers[0].first <= 2 && p.buffers[0].end >= 6);
    repaint(&p, 0, &t, font, a, expected);
    /* Cursor-only update, then selection and alternate screen. */
    p.buffers[1].busy = false;
    feed(&t, "\033[?25h\033[2;2H");
    presentation_collect(&p, t.cf);
    repaint(&p, 1, &t, font, b, expected);
    p.buffers[0].busy = false;
    terminal_selectStart(&t, 2, 2, false);
    terminal_selectUpdate(&t, gx * 3, gy * 2);
    presentation_collect(&p, t.cf);
    repaint(&p, 0, &t, font, a, expected);
    /* Reset clears a selection even on rows far from the cursor. Reuse
     * the selected buffer while the other one is still busy. */
    p.buffers[0].busy = false;
    feed(&t, "\033[8;1H\033[!p");
    presentation_collect(&p, t.cf);
    repaint(&p, 0, &t, font, a, expected);
    p.buffers[1].busy = false;
    feed(&t, "\033[?1049hAlternate");
    presentation_collect(&p, t.cf);
    repaint(&p, 1, &t, font, b, expected);
    p.buffers[0].busy = false;
    feed(&t, "\033[?1049l");
    presentation_collect(&p, t.cf);
    repaint(&p, 0, &t, font, a, expected);
    /* Repaint state and surface commit state are separate. */
    p.buffers[0].busy = false;
    p.dirty = true;
    assert(p.buffers[0].first == p.buffers[0].end);
    repaint(&p, 0, &t, font, a, expected);
    p.buffers[0].busy = p.buffers[1].busy = false;
    assert(terminal_resize(&t, w - gx, h - gy));
    presentation_invalidate(&p);
    presentation_collect(&p, t.cf);
    repaint(&p, 1, &t, font, b, expected);
    terminal_free(&t);
    font_close(font);
    free(a); free(b); free(expected);
}

static void test_keys(void)
{
    struct xkb_context *ctx = xkb_context_new(XKB_CONTEXT_NO_FLAGS);
    struct xkb_rule_names names = {.layout = "us"};
    struct xkb_keymap *map = xkb_keymap_new_from_names(ctx, &names, XKB_KEYMAP_COMPILE_NO_FLAGS);
    assert(map);
    struct xkb_state *state = xkb_state_new(map);
    assert(state);
    Terminal t;
    assert(terminal_init(&t, 8, 16, 80, 80, -1, terminal_defaults()));
    assert(keyboard_press(&t,state,xkb_keymap_key_by_name(map,"AC01")));
    assert(keyboard_press(&t,state,xkb_keymap_key_by_name(map,"RTRN")));
    assert(keyboard_press(&t,state,xkb_keymap_key_by_name(map,"UP")));
    xkb_state_update_mask(state, 1u << xkb_keymap_mod_get_index(map,XKB_MOD_NAME_CTRL),0,0,0,0,0);
    assert(keyboard_press(&t,state,xkb_keymap_key_by_name(map,"AC03")));
    assert(t.writeLen == 6 && !memcmp(t.writeBuf,"a\r\033[A\004",6));
    terminal_free(&t);
    xkb_state_unref(state); xkb_keymap_unref(map); xkb_context_unref(ctx);
}

static void test_mouse(void)
{
    Terminal t;
    TerminalOptions opts = terminal_defaults();
    opts.border = 2;
    assert(terminal_init(&t, 8, 16, 84, 84, -1, opts));
    terminal_mouse(&t, 2, 2, 0, false, false, Mod_none);
    assert(!t.writeLen);
    feed(&t, "\033[?1000;1006;1004h");
    terminal_setHasFocus(&t, true);
    terminal_mouse(&t, 10, 18, 0, false, false, Mod_control);
    terminal_mouse(&t, 10, 18, 0, false, true, Mod_none);
    terminal_mouse(&t, 10, 18, 0, true, false, Mod_none);
    terminal_setHasFocus(&t, false);
    const char expected[] = "\033[I\033[<16;2;2M\033[<0;2;2m\033[O";
    assert(t.writeLen == sizeof expected - 1 && !memcmp(t.writeBuf, expected, t.writeLen));
    t.writePos = t.writeLen = t.writeReplies = 0;
    feed(&t, "\033[?1006l\033[?1003h");
    terminal_mouse(&t, 2, 2, 3, false, true, Mod_none);
    const unsigned char legacy[] = {27, '[', 'M', 67, 33, 33};
    assert(t.writeLen == sizeof legacy && !memcmp(t.writeBuf, legacy, sizeof legacy));
    terminal_free(&t);
}

static void test_selection(void)
{
    Terminal t;
    assert(terminal_init(&t, 8, 16, 80, 80, -1, terminal_defaults()));
    Selection s = {0};
    selection_init(&s);
    /* No primary-selection global. Local paste still applies filtering. */
    char *text = malloc(5);
    assert(text);
    selection_set(&s, strcpy(text, "a\n\033b"), 4, 1);
    feed(&t, "\033[?2004h");
    selection_paste(&s, &t, true);
    assert(t.writeLen == 15 && !memcmp(t.writeBuf, "\033[200~a\rb\033[201~", 15));

    /* Start one byte below the receive limit and exercise both sides
     * of it without copying a whole 64 MiB paste into the PTY queue. */
    int pipefd[2];
    assert(pipe(pipefd) == 0);
    const size_t limit = 64 * 1024 * 1024;
    Transfer *r = &s.transfers[0];
    *r = (Transfer){.fd = pipefd[0], .bytes = malloc(limit+1),
                    .capacity = limit+1, .len = limit-1};
    assert(r->bytes);
    for (int i = 0; i < 2; ++i) {
        struct pollfd fds[TRANSFER_COUNT];
        assert(write(pipefd[1], "X", 1) == 1);
        selection_poll(&s, fds);
        assert(poll(fds, TRANSFER_COUNT, 1000) == 1);
        selection_dispatch(&s, &t, fds);
        if (!i) assert(r->len == limit && r->bytes[limit-1] == 'X');
    }
    assert(r->fd == -1 && !r->bytes && t.writeLen == 15);
    close(pipefd[1]);
    selection_free(&s);
    terminal_free(&t);
}

int main(int argc, char **argv)
{
    assert(argc == 2);
    assert(setlocale(LC_CTYPE, "C.UTF-8"));
    test_buffers(argv[1]);
    test_keys();
    test_mouse();
    test_selection();
    puts("presentation, keyboard, mouse and selection checks passed");
}
