/* Copyright (C) 2026 The Silver Age.
 * Test-only virtual pointer for the private Mango compositor.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#define _POSIX_C_SOURCE 200809L
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <wayland-client.h>

static const struct wl_message pointer_requests[] = {
    {"motion", "uff", NULL}, {"motion_absolute", "uuuuu", NULL},
    {"button", "uuu", NULL}, {"axis", "uuf", NULL}, {"frame", "", NULL},
    {"axis_source", "u", NULL}, {"axis_stop", "uu", NULL},
    {"axis_discrete", "uufi", NULL}, {"destroy", "", NULL}
};
static const struct wl_interface pointer_interface = {
    "zwlr_virtual_pointer_v1", 1, 9, pointer_requests, 0, NULL
};
static const struct wl_interface *types[] = {&wl_seat_interface, &pointer_interface};
static const struct wl_message manager_requests[] = {{"create_virtual_pointer", "?on", types}};
static const struct wl_interface manager_interface = {
    "zwlr_virtual_pointer_manager_v1", 1, 1, manager_requests, 0, NULL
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

static void settle(struct wl_display *display, struct wl_proxy *pointer)
{
    wl_proxy_marshal_flags(pointer, 4, NULL, 1, 0);
    assert(wl_display_roundtrip(display) >= 0);
    struct timespec pause = {.tv_nsec = 250000000};
    nanosleep(&pause, NULL);
}

int main(int argc, char **argv)
{
    assert(argc == 6);
    struct wl_display *display = wl_display_connect(NULL);
    assert(display);
    struct wl_registry *registry = wl_display_get_registry(display);
    wl_registry_add_listener(registry, &listener, NULL);
    assert(wl_display_roundtrip(display) >= 0 && manager && seat);
    struct wl_proxy *pointer = wl_proxy_marshal_flags(manager, 0, &pointer_interface, 1, 0, seat, NULL);
    settle(display, pointer);
    unsigned x1 = (unsigned)atoi(argv[2]), y1 = (unsigned)atoi(argv[3]);
    unsigned x2 = (unsigned)atoi(argv[4]), y2 = (unsigned)atoi(argv[5]);
    wl_proxy_marshal_flags(pointer, 1, NULL, 1, 0, 1u, x1, y1, 1280u, 720u);
    settle(display, pointer);
    if (!strcmp(argv[1], "wheel")) {
        wl_proxy_marshal_flags(pointer, 5, NULL, 1, 0, 0u);
        wl_proxy_marshal_flags(pointer, 7, NULL, 1, 0, 2u, 0u, wl_fixed_from_int(15), 1);
        wl_proxy_marshal_flags(pointer, 7, NULL, 1, 0, 2u, 1u, wl_fixed_from_int(15), 1);
        settle(display, pointer);
    } else {
        unsigned button = !strcmp(argv[1], "middle") ? 0x112u : 0x110u;
        wl_proxy_marshal_flags(pointer, 2, NULL, 1, 0, 2u, button, 1u);
        settle(display, pointer);
        wl_proxy_marshal_flags(pointer, 1, NULL, 1, 0, 3u, x2, y2, 1280u, 720u);
        settle(display, pointer);
        wl_proxy_marshal_flags(pointer, 2, NULL, 1, 0, 4u, button, 0u);
        settle(display, pointer);
    }
    wl_proxy_marshal_flags(pointer, 8, NULL, 1, WL_MARSHAL_FLAG_DESTROY);
    assert(wl_display_roundtrip(display) >= 0);
    wl_proxy_destroy(manager);
    wl_seat_destroy(seat);
    wl_registry_destroy(registry);
    wl_display_disconnect(display);
}
