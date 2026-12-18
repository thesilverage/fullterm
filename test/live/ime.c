/* Copyright (C) 2026 The Silver Age.
 * Test-only input method for the private Wayland session.
 * Uses the wlroots input-method-unstable-v2 protocol.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#define _POSIX_C_SOURCE 200809L
#include <assert.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <wayland-client.h>

static const struct wl_message requests[] = {
    {"commit_string", "s", NULL}, {"set_preedit_string", "sii", NULL},
    {"delete_surrounding_text", "uu", NULL}, {"commit", "u", NULL},
    {"get_input_popup_surface", "no", NULL}, {"grab_keyboard", "n", NULL},
    {"destroy", "", NULL}
};
static const struct wl_message events[] = {
    {"activate", "", NULL}, {"deactivate", "", NULL},
    {"surrounding_text", "suu", NULL}, {"text_change_cause", "u", NULL},
    {"content_type", "uu", NULL}, {"done", "", NULL}, {"unavailable", "", NULL}
};
static const struct wl_interface ime_interface = {
    "zwp_input_method_v2", 1, 7, requests, 7, events
};
static const struct wl_interface *types[] = {&wl_seat_interface, &ime_interface};
static const struct wl_message manager_requests[] = {{"get_input_method", "on", types}};
static const struct wl_interface manager_interface = {
    "zwp_input_method_manager_v2", 1, 1, manager_requests, 0, NULL
};
static struct wl_seat *seat;
static struct wl_proxy *manager;
static bool active, unavailable;
static uint32_t serial;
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

static int dispatch(const void *impl, void *target, uint32_t opcode,
                    const struct wl_message *message, union wl_argument *args)
{
    (void)impl; (void)message; (void)args;
    (void)target;
    if (opcode == 0) active = true;
    if (opcode == 1) active = false;
    if (opcode == 6) unavailable = true;
    if (opcode == 5) ++serial;
    return 0;
}
int main(void)
{
    struct wl_display *display = wl_display_connect(NULL);
    assert(display);
    struct wl_registry *registry = wl_display_get_registry(display);
    wl_registry_add_listener(registry, &listener, NULL);
    assert(wl_display_roundtrip(display) >= 0 && manager && seat);
    struct wl_proxy *ime = wl_proxy_marshal_flags(manager, 0, &ime_interface, 1, 0, seat, NULL);
    wl_proxy_add_dispatcher(ime, dispatch, NULL, NULL);
    puts("ready");
    fflush(stdout);
    while ((!active || !serial) && !unavailable && wl_display_dispatch(display) >= 0) {}
    assert(active && serial);
    struct timespec wait = {.tv_nsec = 250000000};
    nanosleep(&wait, NULL);
    assert(wl_display_roundtrip(display) >= 0);
    wl_proxy_marshal_flags(ime, 0, NULL, 1, 0, "界");
    wl_proxy_marshal_flags(ime, 3, NULL, 1, 0, serial);
    assert(wl_display_roundtrip(display) >= 0);
    nanosleep(&wait, NULL);
    wl_proxy_marshal_flags(ime, 6, NULL, 1, WL_MARSHAL_FLAG_DESTROY);
    wl_display_roundtrip(display);
    wl_proxy_destroy(manager);
    wl_seat_destroy(seat);
    wl_registry_destroy(registry);
    wl_display_disconnect(display);
}
