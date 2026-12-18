/* Copyright (C) 2026 The Silver Age.
 * Test-only virtual keyboard client for the private Mango display.
 * Protocol request signatures: virtual-keyboard-unstable-v1.
 * https://wayland.app/protocols/virtual-keyboard-unstable-v1
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#define _POSIX_C_SOURCE 200809L
#include <assert.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <time.h>
#include <wayland-client.h>
#include <xkbcommon/xkbcommon.h>

static const struct wl_message keyboard_requests[] = {
    {"keymap", "uhu", NULL}, {"key", "uuu", NULL},
    {"modifiers", "uuuu", NULL}, {"destroy", "", NULL}
};
static const struct wl_interface keyboard_interface = {
    "zwp_virtual_keyboard_v1", 1, 4, keyboard_requests, 0, NULL
};
static const struct wl_interface *create_types[] = {&wl_seat_interface, &keyboard_interface};
static const struct wl_message manager_requests[] = {{"create_virtual_keyboard", "on", create_types}};
static const struct wl_interface manager_interface = {
    "zwp_virtual_keyboard_manager_v1", 1, 1, manager_requests, 0, NULL
};
static struct wl_seat *seat;
static struct wl_proxy *manager;
static void global(void *data, struct wl_registry *registry, uint32_t name,
                   const char *interface, uint32_t version)
{
    (void)data; (void)version;
    if (!strcmp(interface, "wl_seat")) seat = wl_registry_bind(registry, name, &wl_seat_interface, 1);
    if (!strcmp(interface, manager_interface.name)) manager = wl_registry_bind(registry, name, &manager_interface, 1);
}
static void removed(void *data, struct wl_registry *registry, uint32_t name)
{ (void)data; (void)registry; (void)name; }
static const struct wl_registry_listener listener = {global, removed};

static void send_symbol(struct wl_display *display, struct wl_proxy *keyboard, struct xkb_keymap *map,
                        xkb_keysym_t sym, uint32_t mods, uint32_t *time, bool hold)
{
    uint32_t shift = 1u << xkb_keymap_mod_get_index(map, XKB_MOD_NAME_SHIFT);
    for (xkb_keycode_t code = xkb_keymap_min_keycode(map); code <= xkb_keymap_max_keycode(map); ++code) {
        for (unsigned level = 0; level <= 1; ++level) {
            const xkb_keysym_t *syms;
            int n = xkb_keymap_key_get_syms_by_level(map, code, 0, level, &syms);
            if (n != 1 || syms[0] != sym) continue;
            wl_proxy_marshal_flags(keyboard, 2, NULL, 1, 0, mods | (level ? shift : 0), 0u, 0u, 0u);
            wl_proxy_marshal_flags(keyboard, 1, NULL, 1, 0, (*time)++, code - 8, 1u);
            if (hold) {
                assert(wl_display_roundtrip(display) >= 0);
                struct timespec duration = {.tv_sec = 1};
                nanosleep(&duration, NULL);
            }
            wl_proxy_marshal_flags(keyboard, 1, NULL, 1, 0, (*time)++, code - 8, 0u);
            wl_proxy_marshal_flags(keyboard, 2, NULL, 1, 0, 0u, 0u, 0u, 0u);
            return;
        }
    }
    fprintf(stderr, "No US key for symbol %u\n", sym);
    exit(1);
}

int main(int argc, char **argv)
{
    assert(argc >= 2);
    struct wl_display *display = wl_display_connect(NULL);
    assert(display);
    struct wl_registry *registry = wl_display_get_registry(display);
    wl_registry_add_listener(registry, &listener, NULL);
    assert(wl_display_roundtrip(display) >= 0 && manager && seat);
    struct wl_proxy *keyboard = wl_proxy_marshal_flags(manager, 0, &keyboard_interface, 1, 0, seat, NULL);
    struct xkb_context *ctx = xkb_context_new(XKB_CONTEXT_NO_FLAGS);
    struct xkb_rule_names names = {.layout = "us", .options = "compose:ralt"};
    struct xkb_keymap *map = xkb_keymap_new_from_names(ctx, &names, XKB_KEYMAP_COMPILE_NO_FLAGS);
    assert(map);
    char *keymap = xkb_keymap_get_as_string(map, XKB_KEYMAP_FORMAT_TEXT_V1);
    FILE *file = tmpfile();
    assert(file && fwrite(keymap, strlen(keymap)+1, 1, file) == 1 && !fflush(file));
    wl_proxy_marshal_flags(keyboard, 0, NULL, 1, 0, 1u, fileno(file), (uint32_t)strlen(keymap)+1);
    assert(wl_display_roundtrip(display) >= 0);
    /* A headless seat initially has no keyboard. Give the target client time
     * to bind the newly advertised capability and receive the keymap/enter. */
    struct timespec settle = {.tv_nsec = 250000000};
    nanosleep(&settle, NULL);
    uint32_t time = 1;
    for (int i = 1; i < argc; ++i) {
        if (!strcmp(argv[i], "--timestamp")) {
            struct timespec now;
            assert(!clock_gettime(CLOCK_MONOTONIC, &now));
            printf("%lld\n", (long long)now.tv_sec * 1000000000 + now.tv_nsec);
            fflush(stdout);
            continue;
        }
        if (!strcmp(argv[i], "--idle")) continue;
        if (!strcmp(argv[i], "--page-up") || !strcmp(argv[i], "--page-down")) {
            send_symbol(display, keyboard, map, !strcmp(argv[i], "--page-up") ? XKB_KEY_Page_Up : XKB_KEY_Page_Down,
                        1u << xkb_keymap_mod_get_index(map, XKB_MOD_NAME_SHIFT), &time, false);
        } else if (!strcmp(argv[i], "--paste") || !strcmp(argv[i], "--copy") || !strcmp(argv[i], "--primary")) {
            bool primary = !strcmp(argv[i], "--primary");
            uint32_t mods = 1u << xkb_keymap_mod_get_index(map, XKB_MOD_NAME_SHIFT);
            if (!primary) mods |= 1u << xkb_keymap_mod_get_index(map, XKB_MOD_NAME_CTRL);
            send_symbol(display, keyboard, map, primary ? XKB_KEY_Insert :
                        !strcmp(argv[i], "--copy") ? XKB_KEY_C : XKB_KEY_V, mods, &time, false);
        } else if (!strcmp(argv[i], "--compose")) {
            send_symbol(display, keyboard, map, XKB_KEY_Multi_key, 0, &time, false);
            send_symbol(display, keyboard, map, XKB_KEY_apostrophe, 0, &time, false);
            send_symbol(display, keyboard, map, XKB_KEY_e, 0, &time, false);
        } else if (!strcmp(argv[i], "--repeat")) {
            send_symbol(display, keyboard, map, XKB_KEY_a, 0, &time, true);
        } else if (!strncmp(argv[i], "--ctrl-", 7) && strlen(argv[i]) == 8) {
            send_symbol(display, keyboard, map, (unsigned char)argv[i][7],
                        1u << xkb_keymap_mod_get_index(map, XKB_MOD_NAME_CTRL), &time, false);
        } else if (!strcmp(argv[i], "--interrupt")) {
            send_symbol(display, keyboard, map, XKB_KEY_c, 1u << xkb_keymap_mod_get_index(map, XKB_MOD_NAME_CTRL), &time, false);
        } else {
            for (const char *c = argv[i]; *c; ++c)
                send_symbol(display, keyboard, map, *c == '\n' ? XKB_KEY_Return : (unsigned char)*c, 0, &time, false);
        }
    }
    assert(wl_display_roundtrip(display) >= 0);
    nanosleep(&settle, NULL);
    wl_proxy_marshal_flags(keyboard, 3, NULL, 1, WL_MARSHAL_FLAG_DESTROY);
    assert(wl_display_roundtrip(display) >= 0);
    wl_proxy_destroy(manager);
    wl_seat_destroy(seat);
    wl_registry_destroy(registry);
    wl_display_disconnect(display);
    fclose(file); free(keymap);
    xkb_keymap_unref(map); xkb_context_unref(ctx);
}
