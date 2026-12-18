/* Copyright (C) 2026 The Silver Age.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef FULLTERM_SELECTION_H
#define FULLTERM_SELECTION_H
#include "terminal.h"
#include <poll.h>
#include <wayland-client.h>
#include "protocol/primary-selection-unstable-v1-client.h"

#define TRANSFER_COUNT 16

typedef struct {
    int fd;
    char *bytes;
    size_t len, pos, capacity;
    bool sending;
} Transfer;

typedef struct {
    struct wl_data_device_manager *manager;
    struct wl_data_device *device;
    struct wl_data_offer *offer;
    struct wl_data_source *source;
    struct zwp_primary_selection_device_manager_v1 *primary_manager;
    struct zwp_primary_selection_device_v1 *primary_device;
    struct zwp_primary_selection_offer_v1 *primary_offer;
    struct zwp_primary_selection_source_v1 *primary_source;
    char *local;
    size_t local_len;
    Transfer transfers[TRANSFER_COUNT];
} Selection;

void selection_init(Selection *s);
void selection_seat(Selection *s, struct wl_seat *seat);
void selection_remove(Selection *s);
void selection_free(Selection *s);
void selection_copy(Selection *s, bool primary, uint32_t serial);
void selection_paste(Selection *s, Terminal *t, bool primary);
void selection_set(Selection *s, char *text, size_t len, uint32_t serial);
void selection_poll(Selection *s, struct pollfd *fds);
void selection_dispatch(Selection *s, Terminal *t, const struct pollfd *fds);
#endif
