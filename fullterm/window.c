/* Copyright (C) 2026 The Silver Age.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#define _POSIX_C_SOURCE 200809L
#include "grid.h"
#include "settings.h"
#include "selection.h"
#include "protocol/text-input-unstable-v3-client.h"
#include <time.h>
#include <locale.h>
#include <xkbcommon/xkbcommon-compose.h>
#include "keyboard.h"
#include "presentation.h"
#include "pty.h"
#include <errno.h>
#include <poll.h>
#include <signal.h>
#include "protocol/xdg-shell-client.h"
#include <wayland-client.h>
#include <limits.h>
#include <fcntl.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

struct window;
struct buffer {
    struct wl_buffer *proxy;
    BufferDamage *damage;
};
struct pool {
    struct pool *next;
    struct buffer buffers[2];
    void *mapping;
    size_t bytes;
    int width, height, stride;
    Presentation presentation;
};
struct output {
    struct output *next;
    struct window *window;
    struct wl_output *proxy;
    uint32_t name;
    int scale;
    bool entered;
};
struct window {
    struct wl_display *display;
    struct wl_registry *registry;
    struct wl_compositor *compositor;
    struct wl_shm *shm;
    struct xdg_wm_base *shell;
    struct wl_surface *surface;
    struct xdg_surface *xdg;
    struct xdg_toplevel *toplevel;
    struct output *outputs;
    struct wl_seat *seat;
    uint32_t seat_name;
    struct wl_keyboard *keyboard;
    struct wl_pointer *pointer;
    Selection selection;
    struct zwp_text_input_manager_v3 *text_manager;
    struct zwp_text_input_v3 *text_input;
    char *ime_commit;
    int ime_x, ime_y, ime_width, ime_height;
    bool ime_focused, pointer_inside, selecting;
    int pointer_x, pointer_y, last_button;
    uint32_t last_release, input_serial;
    struct {
        int steps;
        bool discrete;
        double frame, remainder;
    } wheel[2];
    unsigned buttons;
    struct xkb_context *xkb;
    struct xkb_state *key_state;
    struct wl_callback *frame;
    Terminal terminal;
    pid_t child;
    int master;
    bool focused;
    struct pool *current, *retired;
    struct font *font;
    const Settings *settings;
    struct xkb_compose_state *compose;
    int repeat_rate, repeat_delay;
    uint32_t repeat_code;
    int64_t repeat_at;
    int width, height, next_width, next_height, scale, font_scale;
    bool configured, geometry_dirty, closed, failed;
};

static void released(void *data, struct wl_buffer *proxy)
{
    (void)proxy;
    ((struct buffer *)data)->damage->busy = false;
}
static const struct wl_buffer_listener buffer_listener = {released};

static void pool_free(struct pool *pool)
{
    for (int i = 0; i < 2; ++i)
        if (pool->buffers[i].proxy) wl_buffer_destroy(pool->buffers[i].proxy);
    if (pool->mapping != MAP_FAILED) munmap(pool->mapping, 2 * pool->bytes);
    free(pool);
}

static struct pool *pool_new(struct window *w, int width, int height)
{
    struct pool *pool = calloc(1, sizeof *pool);
    if (!pool) return NULL;
    pool->mapping = MAP_FAILED;
    presentation_invalidate(&pool->presentation);
    pool->width = width;
    pool->height = height;
    if (buffer_layout(width, height, &pool->stride, &pool->bytes)) goto fail;
    /* The anonymous POSIX file is removed before passing its descriptor. */
    const char *runtime = getenv("XDG_RUNTIME_DIR");
    if (!runtime) goto fail;
    const char suffix[] = "/fullterm-XXXXXX";
    if (strlen(runtime) > SIZE_MAX - sizeof suffix) goto fail;
    char *path = malloc(strlen(runtime) + sizeof suffix);
    if (!path) goto fail;
    strcpy(path, runtime);
    strcat(path, suffix);
    int fd = mkstemp(path);
    if (fd >= 0 && unlink(path) < 0) { close(fd); fd = -1; }
    free(path);
    if (fd < 0) goto fail;
    if (posix_fallocate(fd, 0, (off_t)(2 * pool->bytes)) == 0)
        pool->mapping = mmap(NULL, 2 * pool->bytes, PROT_READ | PROT_WRITE,
                             MAP_SHARED, fd, 0);
    if (pool->mapping == MAP_FAILED) { close(fd); goto fail; }
    struct wl_shm_pool *shm_pool = wl_shm_create_pool(w->shm, fd, (int)(2 * pool->bytes));
    close(fd);
    if (!shm_pool) goto fail;
    for (int i = 0; i < 2; ++i) {
        struct buffer *b = &pool->buffers[i];
        b->damage = &pool->presentation.buffers[i];
        b->proxy = wl_shm_pool_create_buffer(shm_pool, (int)(i * pool->bytes),
                                 width, height, pool->stride, WL_SHM_FORMAT_ARGB8888);
        if (!b->proxy) { wl_shm_pool_destroy(shm_pool); goto fail; }
        wl_buffer_add_listener(b->proxy, &buffer_listener, b);
    }
    wl_shm_pool_destroy(shm_pool);
    return pool;
fail:
    pool_free(pool);
    return NULL;
}

static void reap(struct window *w)
{
    struct pool **p = &w->retired;
    while (*p) {
        struct pool *pool = *p;
        if (pool->presentation.buffers[0].busy || pool->presentation.buffers[1].busy) {
            p = &pool->next;
        } else {
            *p = pool->next;
            pool_free(pool);
        }
    }
}

static void frame_done(void *data, struct wl_callback *callback, uint32_t time)
{
    (void)time;
    struct window *w = data;
    wl_callback_destroy(callback);
    w->frame = NULL;
}
static const struct wl_callback_listener frame_listener = {frame_done};

static char *decode_selection(const char *text, size_t *length)
{
    static const char alphabet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    size_t size = strlen(text);
    char *out = malloc(size + 1);
    if (!out) return NULL;
    unsigned bits = 0, count = 0;
    size_t n = 0;
    for (; *text && *text != '='; ++text) {
        const char *p = strchr(alphabet, *text);
        if (!p) { free(out); return NULL; }
        bits = (bits << 6) | (unsigned)(p - alphabet);
        count += 6;
        if (count >= 8) {
            count -= 8;
            out[n++] = (char)(bits >> count);
        }
    }
    if (count == 6 || (count && (bits & ((1u << count) - 1)))) { free(out); return NULL; }
    if (*text && (!count || strcmp(text, count == 4 ? "==" : "="))) { free(out); return NULL; }
    out[n] = 0;
    *length = n;
    return out;
}

static void osc(void *data, int command, const char *arg)
{
    struct window *w = data;
    if (command == 0 || command == 2) xdg_toplevel_set_title(w->toplevel, arg);
    if (command == 52 && w->focused && w->input_serial) {
        const char *text = strchr(arg, ';');
        if (!text || !strcmp(text + 1, "?")) return;
        bool primary = arg[0] == 'p';
        if (arg[0] != ';' && arg[0] != 'c' && !primary) return;
        size_t len;
        char *decoded = decode_selection(text + 1, &len);
        if (!decoded) return;
        if (primary) selection_set(&w->selection, decoded, len, w->input_serial);
        else {
            char *old = w->selection.local;
            size_t old_len = w->selection.local_len;
            w->selection.local = decoded;
            w->selection.local_len = len;
            selection_copy(&w->selection, false, w->input_serial);
            w->selection.local = old;
            w->selection.local_len = old_len;
            free(decoded);
        }
    }
}

static int resize_terminal(struct window *w)
{
    if (w->scale > 64 || w->width > INT_MAX / w->scale || w->height > INT_MAX / w->scale)
        return -1;
    int width = w->width * w->scale, height = w->height * w->scale;
    bool resized = !w->current || w->current->width != width || w->current->height != height;
    bool scale_changed = w->font_scale != w->scale;
    if (resized) {
        struct pool *pool = pool_new(w, width, height);
        if (!pool) return -1;
        if (w->current) {
            w->current->next = w->retired;
            w->retired = w->current;
        }
        w->current = pool;
    }
    if (scale_changed) {
        struct font *font = font_open_styles(w->settings->font, w->settings->wide_font, w->settings->bold,
            w->settings->italic, w->settings->bold_italic, w->settings->pixels * w->scale);
        if (!font) return -1;
        font_close(w->font);
        w->font = font;
        w->font_scale = w->scale;
    }
    Terminal *t = &w->terminal;
    int gx = font_width(w->font), gy = font_height(w->font), border = w->settings->terminal.border * w->scale;
    if (w->child == 0) {
        TerminalOptions opts = w->settings->terminal;
        opts.border = border;
        if (!terminal_init(t, gx, gy, width, height, -1, opts)) return -1;
        t->onOsc = osc;
        t->userdata = w;
        terminal_setHasFocus(t, w->focused);
        char *shell[] = {(char *)w->settings->shell, NULL};
        w->child = pty_spawn(&w->master, t->nCols, t->nRows,
            w->settings->command ? w->settings->command : w->settings->shell ? shell : NULL);
        if (w->child < 0) return -1;
        int flags = fcntl(w->master, F_GETFL);
        if (flags < 0 || fcntl(w->master, F_SETFL, flags | O_NONBLOCK) < 0) return -1;
        t->ptyFd = w->master;
    } else if (resized || scale_changed) {
        t->glyphPx = gx;
        t->glyphPy = gy;
        t->opts.border = border;
        if (!terminal_resize(t, width, height)) return -1;
    }
    if (resized || scale_changed) presentation_invalidate(&w->current->presentation);
    /* A configure acknowledgement may require a commit with unchanged pixels. */
    w->current->presentation.dirty = true;
    w->geometry_dirty = false;
    return 0;
}

static void ime_rectangle(struct window *w)
{
    Terminal *t = &w->terminal;
    if (!w->ime_focused || !t->cf) return;
    int x = (t->opts.border + t->posX * t->glyphPx) / w->scale;
    int y = (t->opts.border + t->posY * t->glyphPy) / w->scale;
    int width = t->glyphPx / w->scale;
    int height = t->glyphPy / w->scale;
    if (x == w->ime_x && y == w->ime_y && width == w->ime_width && height == w->ime_height) return;
    w->ime_x = x;
    w->ime_y = y;
    w->ime_width = width;
    w->ime_height = height;
    zwp_text_input_v3_set_cursor_rectangle(w->text_input, x, y, width, height);
    zwp_text_input_v3_commit(w->text_input);
}

static int redraw(struct window *w)
{
    reap(w);
    if (!w->configured || (w->frame && !w->geometry_dirty)) return 0;
    if (w->geometry_dirty && resize_terminal(w) < 0) return -1;
    struct pool *pool = w->current;
    Terminal *t = &w->terminal;
    ime_rectangle(w);
    Presentation *p = &pool->presentation;
    presentation_collect(p, t->cf);
    int i = presentation_acquire(p);
    if (i < 0) return 0;
    BufferDamage *damage = &p->buffers[i];
    uint32_t *pixels = (uint32_t *)((char *)pool->mapping + i * pool->bytes);
    screen_draw_rows(w->font, t->cf, pixels, pool->width, pool->height,
                     (size_t)pool->stride / 4, t->opts.border, t->opts.bg,
                     t->opts.opacity, w->settings->show_wraps, damage->first, damage->end, damage->full);
    wl_surface_set_buffer_scale(w->surface, w->scale);
    wl_surface_attach(w->surface, pool->buffers[i].proxy, 0, 0);
    wl_surface_damage_buffer(w->surface, 0, 0, pool->width, pool->height);
    if (!w->frame) {
        w->frame = wl_surface_frame(w->surface);
        if (!w->frame) return -1;
        wl_callback_add_listener(w->frame, &frame_listener, w);
    }
    presentation_commit(p, i);
    wl_surface_commit(w->surface);
    return 0;
}

static void update_scale(struct window *w)
{
    int scale = 1;
    for (struct output *o = w->outputs; o; o = o->next)
        if (o->entered && o->scale > scale) scale = o->scale;
    if (scale != w->scale) { w->scale = scale; w->geometry_dirty = true; }
}

static void output_geometry(void *data, struct wl_output *o, int32_t x, int32_t y,
    int32_t pw, int32_t ph, int32_t subpixel, const char *make,
    const char *model, int32_t transform)
{
    (void)data; (void)o; (void)x; (void)y; (void)pw; (void)ph;
    (void)subpixel; (void)make; (void)model; (void)transform;
}
static void output_mode(void *data, struct wl_output *o, uint32_t flags,
                        int32_t width, int32_t height, int32_t refresh)
{
    (void)data; (void)o; (void)flags; (void)width; (void)height; (void)refresh;
}
static void output_done(void *data, struct wl_output *o)
{
    (void)o;
    update_scale(((struct output *)data)->window);
}
static void output_scale(void *data, struct wl_output *o, int32_t factor)
{
    (void)o;
    ((struct output *)data)->scale = factor;
}
static const struct wl_output_listener output_listener = {
    .geometry = output_geometry, .mode = output_mode,
    .done = output_done, .scale = output_scale
};

static void surface_output(struct window *w, struct wl_output *proxy, bool entered)
{
    for (struct output *o = w->outputs; o; o = o->next)
        if (o->proxy == proxy) o->entered = entered;
    update_scale(w);
}
static void surface_enter(void *data, struct wl_surface *s, struct wl_output *o)
{
    (void)s;
    surface_output(data, o, true);
}
static void surface_leave(void *data, struct wl_surface *s, struct wl_output *o)
{
    (void)s;
    surface_output(data, o, false);
}
static const struct wl_surface_listener surface_listener = {
    .enter = surface_enter, .leave = surface_leave
};

static void ping(void *data, struct xdg_wm_base *shell, uint32_t serial)
{
    (void)data;
    xdg_wm_base_pong(shell, serial);
}
static const struct xdg_wm_base_listener shell_listener = {ping};

static void configured(void *data, struct xdg_surface *xdg, uint32_t serial)
{
    struct window *w = data;
    xdg_surface_ack_configure(xdg, serial);
    w->width = w->next_width;
    w->height = w->next_height;
    w->configured = w->geometry_dirty = true;
}
static const struct xdg_surface_listener xdg_listener = {configured};

static void toplevel_configure(void *data, struct xdg_toplevel *top,
                               int32_t width, int32_t height, struct wl_array *states)
{
    (void)top; (void)states;
    struct window *w = data;
    w->next_width = width > 0 ? width : w->width;
    w->next_height = height > 0 ? height : w->height;
}
static void toplevel_close(void *data, struct xdg_toplevel *top)
{
    (void)top;
    ((struct window *)data)->closed = true;
}
static const struct xdg_toplevel_listener top_listener = {
    .configure = toplevel_configure, .close = toplevel_close
};

static void keymap(void *data, struct wl_keyboard *keyboard, uint32_t format,
                   int32_t fd, uint32_t size)
{
    (void)keyboard;
    struct window *w = data;
    struct xkb_state *state = NULL;
    if (format == WL_KEYBOARD_KEYMAP_FORMAT_XKB_V1 && size) {
        const char *map = mmap(NULL, size, PROT_READ, MAP_PRIVATE, fd, 0);
        if (map != MAP_FAILED) {
            struct xkb_keymap *keys = xkb_keymap_new_from_buffer(w->xkb, map,
                size - 1, XKB_KEYMAP_FORMAT_TEXT_V1, XKB_KEYMAP_COMPILE_NO_FLAGS);
            if (keys) {
                state = xkb_state_new(keys);
                xkb_keymap_unref(keys);
            }
            munmap((void *)map, size);
        }
    }
    close(fd);
    xkb_state_unref(w->key_state);
    w->key_state = state;
    w->repeat_at = 0;
    if (w->compose) xkb_compose_state_reset(w->compose);
}

static void focus(struct window *w, bool focused)
{
    w->focused = focused;
    if (!focused) {
        w->repeat_at = 0;
        w->input_serial = 0;
        if (w->compose) xkb_compose_state_reset(w->compose);
    }
    if (w->terminal.cf) terminal_setHasFocus(&w->terminal, focused);
}
static void keyboard_enter(void *data, struct wl_keyboard *keyboard, uint32_t serial,
                           struct wl_surface *surface, struct wl_array *keys)
{
    (void)keyboard; (void)serial; (void)keys;
    struct window *w = data;
    focus(w, surface == w->surface);
}
static void keyboard_leave(void *data, struct wl_keyboard *keyboard, uint32_t serial,
                           struct wl_surface *surface)
{
    (void)keyboard; (void)serial; (void)surface;
    focus(data, false);
}
static int64_t milliseconds(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

static bool press(struct window *w, uint32_t code)
{
    if (w->compose) {
        xkb_compose_state_feed(w->compose, xkb_state_key_get_one_sym(w->key_state, code));
        switch (xkb_compose_state_get_status(w->compose)) {
        case XKB_COMPOSE_COMPOSING: return true;
        case XKB_COMPOSE_CANCELLED:
            xkb_compose_state_reset(w->compose);
            return true;
        case XKB_COMPOSE_COMPOSED: {
            int len = xkb_compose_state_get_utf8(w->compose, NULL, 0);
            char *text = malloc((size_t)len + 1);
            if (!text) return false;
            xkb_compose_state_get_utf8(w->compose, text, (size_t)len + 1);
            bool ok = terminal_write(&w->terminal, text, (size_t)len, true);
            free(text);
            xkb_compose_state_reset(w->compose);
            return ok;
        }
        default: break;
        }
    }
    return keyboard_press(&w->terminal, w->key_state, code);
}

static void key(void *data, struct wl_keyboard *keyboard, uint32_t serial,
                uint32_t time, uint32_t code, uint32_t state)
{
    (void)keyboard; (void)time;
    struct window *w = data;
    code += 8;
    if (state != WL_KEYBOARD_KEY_STATE_PRESSED) {
        if (code == w->repeat_code) w->repeat_at = 0;
        return;
    }
    if (!w->focused || w->child <= 0 || !w->key_state) return;
    w->input_serial = serial;
    xkb_keysym_t sym = xkb_state_key_get_one_sym(w->key_state, code);
    bool shift = xkb_state_mod_name_is_active(w->key_state, XKB_MOD_NAME_SHIFT, XKB_STATE_MODS_EFFECTIVE) > 0;
    bool ctrl = xkb_state_mod_name_is_active(w->key_state, XKB_MOD_NAME_CTRL, XKB_STATE_MODS_EFFECTIVE) > 0;
    bool alt = xkb_state_mod_name_is_active(w->key_state, XKB_MOD_NAME_ALT, XKB_STATE_MODS_EFFECTIVE) > 0;
    if (shift && ctrl && !alt && sym == XKB_KEY_C) { selection_copy(&w->selection, false, serial); return; }
    if (shift && ctrl && !alt && sym == XKB_KEY_V) { selection_paste(&w->selection, &w->terminal, false); return; }
    if (shift && !ctrl && !alt && sym == XKB_KEY_Insert) { selection_paste(&w->selection, &w->terminal, true); return; }
    if (w->selecting && (sym == XKB_KEY_space || sym == XKB_KEY_KP_Space)) {
        terminal_selectRectangularModeToggle(&w->terminal);
        return;
    }
    if (!press(w, code)) w->failed = true;
    if (w->compose && xkb_compose_state_get_status(w->compose) == XKB_COMPOSE_COMPOSING) { w->repeat_at = 0; return; }
    if (w->repeat_rate > 0 && xkb_keymap_key_repeats(xkb_state_get_keymap(w->key_state), code)) {
        w->repeat_code = code;
        w->repeat_at = milliseconds() + w->repeat_delay;
    }
}
static void modifiers(void *data, struct wl_keyboard *keyboard, uint32_t serial,
                      uint32_t depressed, uint32_t latched, uint32_t locked, uint32_t group)
{
    (void)keyboard; (void)serial;
    struct window *w = data;
    if (w->key_state) xkb_state_update_mask(w->key_state, depressed, latched, locked, 0, 0, group);
}
static void repeat_info(void *data, struct wl_keyboard *keyboard, int32_t rate, int32_t delay)
{
    (void)keyboard;
    struct window *w = data;
    w->repeat_rate = rate;
    w->repeat_delay = delay > 0 ? delay : 0;
    w->repeat_at = 0;
}
static const struct wl_keyboard_listener keyboard_listener = {
    .keymap = keymap, .enter = keyboard_enter, .leave = keyboard_leave,
    .key = key, .modifiers = modifiers, .repeat_info = repeat_info
};
static void keyboard_remove(struct window *w)
{
    if (w->keyboard) {
        if (wl_keyboard_get_version(w->keyboard) >= WL_KEYBOARD_RELEASE_SINCE_VERSION)
            wl_keyboard_release(w->keyboard);
        else wl_keyboard_destroy(w->keyboard);
    }
    w->keyboard = NULL;
    xkb_state_unref(w->key_state);
    w->key_state = NULL;
    focus(w, false);
}
static VtModifier pointer_mod(struct window *w)
{
    if (!w->key_state) return Mod_none;
    VtModifier mod = Mod_none;
    if (xkb_state_mod_name_is_active(w->key_state, XKB_MOD_NAME_SHIFT, XKB_STATE_MODS_EFFECTIVE) > 0) mod |= Mod_shift;
    if (xkb_state_mod_name_is_active(w->key_state, XKB_MOD_NAME_CTRL, XKB_STATE_MODS_EFFECTIVE) > 0) mod |= Mod_control;
    if (xkb_state_mod_name_is_active(w->key_state, XKB_MOD_NAME_ALT, XKB_STATE_MODS_EFFECTIVE) > 0) mod |= Mod_alt;
    return mod;
}
static bool mouse_reporting(struct window *w)
{
    return !w->selecting && !(pointer_mod(w) & Mod_shift) &&
        w->terminal.mouseTrk.mode != Mouse_Disabled;
}
static void pointer_motion(void *data, struct wl_pointer *pointer, uint32_t time, wl_fixed_t x, wl_fixed_t y)
{
    (void)pointer; (void)time;
    struct window *w = data;
    w->pointer_x = (int)(wl_fixed_to_double(x) * w->scale);
    w->pointer_y = (int)(wl_fixed_to_double(y) * w->scale);
    if (!w->pointer_inside || !w->terminal.cf) return;
    if (w->selecting) terminal_selectUpdate(&w->terminal, w->pointer_x, w->pointer_y);
    else if (mouse_reporting(w)) {
        int button = w->buttons & 1 ? 0 : w->buttons & 2 ? 1 : w->buttons & 4 ? 2 : 3;
        terminal_mouse(&w->terminal, w->pointer_x, w->pointer_y, button, false, true, pointer_mod(w));
    }
}
static void pointer_enter(void *data, struct wl_pointer *pointer, uint32_t serial,
                          struct wl_surface *surface, wl_fixed_t x, wl_fixed_t y)
{
    (void)serial;
    struct window *w = data;
    w->pointer_inside = surface == w->surface;
    pointer_motion(data, pointer, 0, x, y);
}
static void pointer_leave(void *data, struct wl_pointer *pointer, uint32_t serial, struct wl_surface *surface)
{
    (void)pointer; (void)serial; (void)surface;
    struct window *w = data;
    w->pointer_inside = w->selecting = false;
    w->buttons = 0;
}
static void pointer_button(void *data, struct wl_pointer *pointer, uint32_t serial, uint32_t time,
                           uint32_t code, uint32_t state)
{
    (void)pointer;
    struct window *w = data;
    if (!w->pointer_inside || !w->terminal.cf) return;
    int button = code == 0x110 ? 0 : code == 0x112 ? 1 : code == 0x111 ? 2 :
                 code >= 0x113 && code <= 0x116 ? (int)(code - 0x113 + 128) : -1;
    if (button < 0) return;
    w->input_serial = serial;
    bool down = state == WL_POINTER_BUTTON_STATE_PRESSED;
    if (button < 3) {
        if (down) w->buttons |= 1u << button;
        else w->buttons &= ~(1u << button);
    }
    if (mouse_reporting(w)) {
        terminal_mouse(&w->terminal, w->pointer_x, w->pointer_y, button, !down, false, pointer_mod(w));
        return;
    }
    if (down && (button == 0 || button == 2)) {
        bool cycle = w->last_button == button && time - w->last_release < 300;
        w->selecting = true;
        if (button == 0) terminal_selectStart(&w->terminal, w->pointer_x, w->pointer_y, cycle);
        else terminal_selectExtend(&w->terminal, w->pointer_x, w->pointer_y, cycle);
    } else if (!down && w->selecting && (button == 0 || button == 2)) {
        w->selecting = false;
        w->last_button = button;
        w->last_release = time;
        size_t len = 0;
        char *text = terminal_selectFinish(&w->terminal, &len);
        selection_set(&w->selection, text, len, serial);
        if (text && w->settings->auto_copy) selection_copy(&w->selection, false, serial);
    } else if (!down && button == 1 && w->focused)
        selection_paste(&w->selection, &w->terminal, true);
}
static void scroll_steps(struct window *w, uint32_t axis, int steps)
{
    if (!w->pointer_inside || !w->terminal.cf) return;
    if (steps > 100) steps = 100;
    if (steps < -100) steps = -100;
    for (; steps; steps += steps < 0 ? 1 : -1) {
        bool up = steps < 0;
        if (mouse_reporting(w)) {
            int button = 64 + 2 * (int)axis + !up;
            terminal_mouse(&w->terminal, w->pointer_x, w->pointer_y, button, false, false, pointer_mod(w));
        } else if (axis == WL_POINTER_AXIS_VERTICAL_SCROLL) {
            if (up) terminal_mouseWheelUp(&w->terminal);
            else terminal_mouseWheelDown(&w->terminal);
        }
    }
}
static void pointer_frame(void *data, struct wl_pointer *p)
{
    (void)p;
    struct window *w = data;
    for (uint32_t axis = 0; axis < 2; ++axis) {
        if (w->wheel[axis].discrete) scroll_steps(w, axis, w->wheel[axis].steps);
        else {
            w->wheel[axis].remainder += w->wheel[axis].frame;
            int steps = (int)(w->wheel[axis].remainder / 10);
            w->wheel[axis].remainder -= steps * 10;
            scroll_steps(w, axis, steps);
        }
        w->wheel[axis].frame = 0;
        w->wheel[axis].steps = 0;
        w->wheel[axis].discrete = false;
    }
}
static void pointer_axis(void *data, struct wl_pointer *pointer, uint32_t time, uint32_t axis, wl_fixed_t value)
{
    (void)time;
    struct window *w = data;
    if (axis >= 2) return;
    w->wheel[axis].frame += wl_fixed_to_double(value);
    if (wl_pointer_get_version(pointer) < 5) pointer_frame(data, pointer);
}
static void pointer_source(void *data, struct wl_pointer *p, uint32_t source) { (void)data; (void)p; (void)source; }
static void pointer_stop(void *data, struct wl_pointer *p, uint32_t time, uint32_t axis)
{ (void)data; (void)p; (void)time; (void)axis; }
static void pointer_discrete(void *data, struct wl_pointer *p, uint32_t axis, int32_t discrete)
{
    (void)p;
    struct window *w = data;
    if (axis < 2) {
        w->wheel[axis].discrete = true;
        w->wheel[axis].steps = discrete;
    }
}
static const struct wl_pointer_listener pointer_listener = {
    .enter = pointer_enter, .leave = pointer_leave, .motion = pointer_motion,
    .button = pointer_button, .axis = pointer_axis, .frame = pointer_frame,
    .axis_source = pointer_source, .axis_stop = pointer_stop, .axis_discrete = pointer_discrete
};
static void pointer_remove(struct window *w)
{
    if (!w->pointer) return;
    if (wl_pointer_get_version(w->pointer) >= WL_POINTER_RELEASE_SINCE_VERSION) wl_pointer_release(w->pointer);
    else wl_pointer_destroy(w->pointer);
    w->pointer = NULL;
    w->pointer_inside = w->selecting = false;
    w->buttons = 0;
}
static void ime_enter(void *data, struct zwp_text_input_v3 *input, struct wl_surface *surface)
{
    struct window *w = data;
    if (surface != w->surface) return;
    w->ime_focused = true;
    w->ime_width = w->ime_height = 0;
    zwp_text_input_v3_enable(input);
    zwp_text_input_v3_set_content_type(input, 0, ZWP_TEXT_INPUT_V3_CONTENT_PURPOSE_TERMINAL);
    zwp_text_input_v3_commit(input);
}
static void ime_leave(void *data, struct zwp_text_input_v3 *input, struct wl_surface *surface)
{
    (void)input; (void)surface;
    struct window *w = data;
    w->ime_focused = false;
    free(w->ime_commit);
    w->ime_commit = NULL;
}
static void ime_preedit(void *data, struct zwp_text_input_v3 *input, const char *text, int32_t begin, int32_t end)
{ (void)data; (void)input; (void)text; (void)begin; (void)end; }
static void ime_commit(void *data, struct zwp_text_input_v3 *input, const char *text)
{
    (void)input;
    struct window *w = data;
    free(w->ime_commit);
    w->ime_commit = text ? strdup(text) : NULL;
}
static void ime_delete(void *data, struct zwp_text_input_v3 *input, uint32_t before, uint32_t after)
{ (void)data; (void)input; (void)before; (void)after; }
static void ime_done(void *data, struct zwp_text_input_v3 *input, uint32_t serial)
{
    (void)input; (void)serial;
    struct window *w = data;
    if (w->ime_focused && w->terminal.cf && w->ime_commit)
        if (!terminal_write(&w->terminal, w->ime_commit, strlen(w->ime_commit), true)) w->failed = true;
    free(w->ime_commit);
    w->ime_commit = NULL;
}
static const struct zwp_text_input_v3_listener ime_listener = {
    .enter = ime_enter, .leave = ime_leave, .preedit_string = ime_preedit,
    .commit_string = ime_commit, .delete_surrounding_text = ime_delete, .done = ime_done
};
static void desktop_seat(struct window *w)
{
    selection_seat(&w->selection, w->seat);
    if (w->seat && w->text_manager && !w->text_input) {
        w->text_input = zwp_text_input_manager_v3_get_text_input(w->text_manager, w->seat);
        zwp_text_input_v3_add_listener(w->text_input, &ime_listener, w);
    }
}

static void seat_capabilities(void *data, struct wl_seat *seat, uint32_t capabilities)
{
    struct window *w = data;
    if (capabilities & WL_SEAT_CAPABILITY_KEYBOARD) {
        if (!w->keyboard) {
            w->keyboard = wl_seat_get_keyboard(seat);
            wl_keyboard_add_listener(w->keyboard, &keyboard_listener, w);
        }
    } else keyboard_remove(w);
    if (capabilities & WL_SEAT_CAPABILITY_POINTER) {
        if (!w->pointer) {
            w->pointer = wl_seat_get_pointer(seat);
            wl_pointer_add_listener(w->pointer, &pointer_listener, w);
        }
    } else pointer_remove(w);
}
static void seat_name(void *data, struct wl_seat *seat, const char *name)
{
    (void)data; (void)seat; (void)name;
}
static const struct wl_seat_listener seat_listener = {
    .capabilities = seat_capabilities, .name = seat_name
};
static void seat_remove(struct window *w)
{
    keyboard_remove(w);
    pointer_remove(w);
    selection_remove(&w->selection);
    if (w->text_input) zwp_text_input_v3_destroy(w->text_input);
    w->text_input = NULL;
    ime_leave(w, NULL, NULL);
    if (!w->seat) return;
    if (wl_seat_get_version(w->seat) >= WL_SEAT_RELEASE_SINCE_VERSION)
        wl_seat_release(w->seat);
    else wl_seat_destroy(w->seat);
    w->seat = NULL;
}

static void global(void *data, struct wl_registry *reg, uint32_t name,
                   const char *interface, uint32_t version)
{
    struct window *w = data;
    if (!strcmp(interface, "wl_compositor") && version >= 4 && !w->compositor)
        w->compositor = wl_registry_bind(reg, name, &wl_compositor_interface, 4);
    else if (!strcmp(interface, "wl_seat") && !w->seat) {
        w->seat = wl_registry_bind(reg, name, &wl_seat_interface, version < 5 ? version : 5);
        w->seat_name = name;
        wl_seat_add_listener(w->seat, &seat_listener, w);
    } else if (!strcmp(interface, "wl_data_device_manager") && !w->selection.manager)
        w->selection.manager = wl_registry_bind(reg, name, &wl_data_device_manager_interface, 1);
    else if (!strcmp(interface, "zwp_primary_selection_device_manager_v1") && !w->selection.primary_manager)
        w->selection.primary_manager = wl_registry_bind(reg, name, &zwp_primary_selection_device_manager_v1_interface, 1);
    else if (!strcmp(interface, "zwp_text_input_manager_v3") && !w->text_manager)
        w->text_manager = wl_registry_bind(reg, name, &zwp_text_input_manager_v3_interface, 1);
    else if (!strcmp(interface, "wl_shm") && !w->shm)
        w->shm = wl_registry_bind(reg, name, &wl_shm_interface, 1);
    else if (!strcmp(interface, "xdg_wm_base") && !w->shell) {
        w->shell = wl_registry_bind(reg, name, &xdg_wm_base_interface, 1);
        xdg_wm_base_add_listener(w->shell, &shell_listener, w);
    } else if (!strcmp(interface, "wl_output") && version >= 2) {
        struct output *o = calloc(1, sizeof *o);
        if (!o) { w->failed = true; return; }
        o->window = w;
        o->name = name;
        o->scale = 1;
        o->proxy = wl_registry_bind(reg, name, &wl_output_interface, 2);
        o->next = w->outputs;
        w->outputs = o;
        wl_output_add_listener(o->proxy, &output_listener, o);
    }
    desktop_seat(w);
}
static void global_remove(void *data, struct wl_registry *reg, uint32_t name)
{
    (void)reg;
    struct window *w = data;
    if (w->seat && name == w->seat_name) {
        seat_remove(w);
    }
    for (struct output **p = &w->outputs; *p; p = &(*p)->next) {
        if ((*p)->name == name) {
            struct output *o = *p;
            *p = o->next;
            wl_output_destroy(o->proxy);
            free(o);
            update_scale(w);
            break;
        }
    }
}
static const struct wl_registry_listener registry_listener = {global, global_remove};

/* SIGCHLD wakes poll even when another process still holds the slave PTY. */
static volatile sig_atomic_t child_signal_fd = -1;
static void child_signal(int sig)
{
    (void)sig;
    int saved = errno;
    if (child_signal_fd >= 0) {
        char byte = 0;
        ssize_t written;
        do written = write(child_signal_fd, &byte, 1);
        while (written < 0 && errno == EINTR);
    }
    errno = saved;
}

static bool signal_pipe(int fds[2])
{
    if (pipe(fds) < 0) return false;
    for (int i = 0; i < 2; ++i) {
        if (fcntl(fds[i], F_SETFD, FD_CLOEXEC) < 0 ||
            fcntl(fds[i], F_SETFL, O_NONBLOCK) < 0) return false;
    }
    return true;
}

static bool event_loop(struct window *w, int child_fd)
{
    while (!w->closed && !w->failed) {
        if (wl_display_dispatch_pending(w->display) < 0) return false;
        if (w->closed || w->failed) break;
        int timeout = -1;
        if (w->repeat_at) {
            int64_t remaining = w->repeat_at - milliseconds();
            if (remaining <= 0) {
                if (!press(w, w->repeat_code)) return false;
                remaining = 1000 / w->repeat_rate;
                if (remaining < 1) remaining = 1;
                w->repeat_at = milliseconds() + remaining;
            }
            timeout = remaining > INT_MAX ? INT_MAX : (int)remaining;
        }
        if (redraw(w) < 0) return false;
        if (w->terminal.failed) return false;
        if (wl_display_prepare_read(w->display) < 0) continue;
        struct pollfd fds[3 + TRANSFER_COUNT] = {
            {wl_display_get_fd(w->display), POLLIN, 0},
            {w->master, POLLIN | (terminal_hasPendingWrite(&w->terminal) ? POLLOUT : 0), 0},
            {child_fd, POLLIN, 0}
        };
        if (wl_display_flush(w->display) < 0) {
            if (errno != EAGAIN) { wl_display_cancel_read(w->display); return false; }
            fds[0].events |= POLLOUT;
        }
        selection_poll(&w->selection, fds + 3);
        int ready = poll(fds, 3 + TRANSFER_COUNT, timeout);
        if (ready < 0) {
            int error = errno;
            wl_display_cancel_read(w->display);
            if (error == EINTR) continue;
            return false;
        }
        if (fds[0].revents & POLLIN) {
            if (wl_display_read_events(w->display) < 0) return false;
        } else wl_display_cancel_read(w->display);
        if (fds[0].revents & (POLLERR | POLLHUP | POLLNVAL)) return false;
        if (fds[0].revents & POLLOUT && wl_display_flush(w->display) < 0 && errno != EAGAIN)
            return false;
        selection_dispatch(&w->selection, &w->terminal, fds + 3);
        /* One bounded read and write per turn, even when output is continuous. */
        if (fds[1].revents & (POLLIN | POLLHUP | POLLERR)) {
            if (!terminal_readPty(&w->terminal)) {
                if (w->terminal.failed) return false;
                close(w->master);
                w->master = w->terminal.ptyFd = -1;
                w->closed = true;
            }
        }
        if (fds[1].revents & POLLNVAL) return false;
        if (w->master >= 0 && fds[1].revents & POLLOUT && !terminal_flushPty(&w->terminal))
            return false;
        if (fds[2].revents & POLLIN) {
            char bytes[64];
            if (read(child_fd, bytes, sizeof bytes) < 0 && errno != EAGAIN && errno != EINTR)
                return false;
        }
        if (w->child > 0) {
            int status;
            pid_t child = pty_reap(w->child, &status);
            if (child == w->child) { w->child = -1; w->closed = true; }
            else if (child < 0) return false;
        }
    }
    return !w->failed;
}

int window_run(const Settings *settings)
{
    struct window w = {
        .settings = settings,
        .width = settings->width, .height = settings->height,
        .scale = 1, .master = -1
    };
    if (settings->cols) {
        struct font *font = font_open(settings->font, settings->wide_font, settings->pixels);
        if (!font) return 1;
        w.width = settings->cols * font_width(font) + 2 * settings->terminal.border;
        w.height = settings->rows * font_height(font) + 2 * settings->terminal.border;
        font_close(font);
    }
    selection_init(&w.selection);
    w.last_button = -1;
    w.next_width = w.width;
    w.next_height = w.height;
    w.display = wl_display_connect(NULL);
    if (!w.display) {
        fprintf(stderr, "fullterm: cannot connect to Wayland display\n");
        return 1;
    }
    signal(SIGPIPE, SIG_IGN);
    w.xkb = xkb_context_new(XKB_CONTEXT_NO_FLAGS);
    if (w.xkb) {
        struct xkb_compose_table *table = xkb_compose_table_new_from_locale(w.xkb,
            setlocale(LC_CTYPE, NULL), XKB_COMPOSE_COMPILE_NO_FLAGS);
        if (table) {
            w.compose = xkb_compose_state_new(table, XKB_COMPOSE_STATE_NO_FLAGS);
            xkb_compose_table_unref(table);
        }
    }
    int child_fds[2] = {-1, -1};
    struct sigaction action = {.sa_handler = child_signal, .sa_flags = SA_NOCLDSTOP};
    struct sigaction old_action;
    sigset_t child_mask, old_mask;
    sigemptyset(&child_mask);
    sigaddset(&child_mask, SIGCHLD);
    sigemptyset(&action.sa_mask);
    bool have_signal = signal_pipe(child_fds);
    if (have_signal) {
        child_signal_fd = child_fds[1];
        have_signal = sigaction(SIGCHLD, &action, &old_action) == 0;
    }
    bool have_mask = have_signal && sigprocmask(SIG_UNBLOCK, &child_mask, &old_mask) == 0;
    if (!have_mask || !w.xkb) w.failed = true;
    w.registry = wl_display_get_registry(w.display);
    wl_registry_add_listener(w.registry, &registry_listener, &w);
    if (wl_display_roundtrip(w.display) < 0 || !w.compositor || !w.shm || !w.shell)
        w.failed = true;
    if (!w.failed) {
        w.surface = wl_compositor_create_surface(w.compositor);
        wl_surface_add_listener(w.surface, &surface_listener, &w);
        w.xdg = xdg_wm_base_get_xdg_surface(w.shell, w.surface);
        xdg_surface_add_listener(w.xdg, &xdg_listener, &w);
        w.toplevel = xdg_surface_get_toplevel(w.xdg);
        xdg_toplevel_add_listener(w.toplevel, &top_listener, &w);
        xdg_toplevel_set_title(w.toplevel, settings->terminal.title);
        xdg_toplevel_set_app_id(w.toplevel, "fullterm");
        wl_surface_commit(w.surface);
        w.failed = !event_loop(&w, child_fds[0]);
    }
    if (w.failed) fprintf(stderr, "fullterm: Wayland initialization or presentation failed\n");
    if (w.master >= 0) close(w.master);
    if (w.child > 0) pty_reap(w.child, NULL);
    child_signal_fd = -1;
    if (have_mask) sigprocmask(SIG_SETMASK, &old_mask, NULL);
    if (have_signal) sigaction(SIGCHLD, &old_action, NULL);
    for (int i = 0; i < 2; ++i) if (child_fds[i] >= 0) close(child_fds[i]);
    seat_remove(&w);
    selection_free(&w.selection);
    if (w.text_manager) zwp_text_input_manager_v3_destroy(w.text_manager);
    xkb_compose_state_unref(w.compose);
    xkb_context_unref(w.xkb);
    terminal_free(&w.terminal);
    if (w.frame) wl_callback_destroy(w.frame);
    if (w.toplevel) xdg_toplevel_destroy(w.toplevel);
    if (w.xdg) xdg_surface_destroy(w.xdg);
    if (w.surface) wl_surface_destroy(w.surface);
    if (w.current) pool_free(w.current);
    while (w.retired) {
        struct pool *pool = w.retired;
        w.retired = pool->next;
        pool_free(pool);
    }
    while (w.outputs) {
        struct output *o = w.outputs;
        w.outputs = o->next;
        wl_output_destroy(o->proxy);
        free(o);
    }
    if (w.shell) xdg_wm_base_destroy(w.shell);
    if (w.shm) wl_shm_destroy(w.shm);
    if (w.compositor) wl_compositor_destroy(w.compositor);
    wl_registry_destroy(w.registry);
    wl_display_disconnect(w.display);
    font_close(w.font);
    return w.failed;
}
