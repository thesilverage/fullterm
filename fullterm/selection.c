/* Copyright (C) 2026 The Silver Age.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#define _POSIX_C_SOURCE 200809L
#include "selection.h"
#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static const char mime[] = "text/plain;charset=utf-8";
static const char plain[] = "text/plain";
static const char utf8[] = "UTF8_STRING";

static const char *choose(const char *old, const char *type)
{
    if (!strcmp(type, mime)) return mime;
    if (!strcmp(type, utf8) && old != mime) return utf8;
    if (!strcmp(type, plain) && !old) return plain;
    return old;
}

static void finish(Transfer *t)
{
    close(t->fd);
    free(t->bytes);
    *t = (Transfer){.fd = -1};
}

static Transfer *transfer(Selection *s, int fd, bool send)
{
    for (int i = 0; i < TRANSFER_COUNT; ++i) {
        Transfer *t = &s->transfers[i];
        if (t->fd >= 0) continue;
        if (fcntl(fd, F_SETFL, O_NONBLOCK) < 0 || fcntl(fd, F_SETFD, FD_CLOEXEC) < 0) break;
        *t = (Transfer){.fd = fd, .sending = send};
        return t;
    }
    close(fd);
    return NULL;
}

void selection_init(Selection *s)
{
    for (int i = 0; i < TRANSFER_COUNT; ++i) s->transfers[i].fd = -1;
}

typedef struct {
    Selection *owner;
    size_t len;
    char bytes[];
} Payload;

static void send_payload(Payload *p, int fd, const char *type)
{
    if (!choose(NULL, type)) { close(fd); return; }
    Transfer *t = transfer(p->owner, fd, true);
    if (!t) return;
    t->bytes = malloc(p->len ? p->len : 1);
    if (!t->bytes) { finish(t); return; }
    memcpy(t->bytes, p->bytes, p->len);
    t->len = p->len;
}

static void source_send(void *data, struct wl_data_source *source, const char *type, int32_t fd)
{
    (void)source;
    send_payload(data, fd, type);
}
static void source_target(void *data, struct wl_data_source *source, const char *type)
{ (void)data; (void)source; (void)type; }
static void source_cancel(void *data, struct wl_data_source *source)
{
    Payload *p = data;
    if (p->owner->source == source) p->owner->source = NULL;
    wl_data_source_destroy(source);
    free(p);
}
static const struct wl_data_source_listener source_listener = {
    .target = source_target, .send = source_send, .cancelled = source_cancel
};

static void primary_send(void *data, struct zwp_primary_selection_source_v1 *source, const char *type, int32_t fd)
{
    (void)source;
    send_payload(data, fd, type);
}
static void primary_cancel(void *data, struct zwp_primary_selection_source_v1 *source)
{
    Payload *p = data;
    if (p->owner->primary_source == source) p->owner->primary_source = NULL;
    zwp_primary_selection_source_v1_destroy(source);
    free(p);
}
static const struct zwp_primary_selection_source_v1_listener primary_source_listener = {
    .send = primary_send, .cancelled = primary_cancel
};

static void offer_mime(void *data, struct wl_data_offer *offer, const char *type)
{
    (void)data;
    wl_data_offer_set_user_data(offer, (void *)choose(wl_data_offer_get_user_data(offer), type));
}
static const struct wl_data_offer_listener offer_listener = {.offer = offer_mime};
static void data_offer(void *data, struct wl_data_device *device, struct wl_data_offer *offer)
{
    (void)data; (void)device;
    wl_data_offer_add_listener(offer, &offer_listener, NULL);
}
static void data_selection(void *data, struct wl_data_device *device, struct wl_data_offer *offer)
{
    (void)device;
    Selection *s = data;
    if (s->offer) wl_data_offer_destroy(s->offer);
    s->offer = offer;
}
static void drag_enter(void *data, struct wl_data_device *device, uint32_t serial,
                       struct wl_surface *surface, wl_fixed_t x, wl_fixed_t y, struct wl_data_offer *offer)
{
    (void)data; (void)device; (void)surface; (void)x; (void)y;
    if (offer) { wl_data_offer_accept(offer, serial, NULL); wl_data_offer_destroy(offer); }
}
static void drag_leave(void *data, struct wl_data_device *device) { (void)data; (void)device; }
static void drag_motion(void *data, struct wl_data_device *device, uint32_t time, wl_fixed_t x, wl_fixed_t y)
{ (void)data; (void)device; (void)time; (void)x; (void)y; }
static const struct wl_data_device_listener device_listener = {
    .data_offer = data_offer, .selection = data_selection, .enter = drag_enter,
    .leave = drag_leave, .motion = drag_motion, .drop = drag_leave
};

static void primary_mime(void *data, struct zwp_primary_selection_offer_v1 *offer, const char *type)
{
    (void)data;
    zwp_primary_selection_offer_v1_set_user_data(offer,
        (void *)choose(zwp_primary_selection_offer_v1_get_user_data(offer), type));
}
static const struct zwp_primary_selection_offer_v1_listener primary_offer_listener = {.offer = primary_mime};
static void primary_offer(void *data, struct zwp_primary_selection_device_v1 *device,
                          struct zwp_primary_selection_offer_v1 *offer)
{
    (void)data; (void)device;
    zwp_primary_selection_offer_v1_add_listener(offer, &primary_offer_listener, NULL);
}
static void primary_selection(void *data, struct zwp_primary_selection_device_v1 *device,
                              struct zwp_primary_selection_offer_v1 *offer)
{
    (void)device;
    Selection *s = data;
    if (s->primary_offer) zwp_primary_selection_offer_v1_destroy(s->primary_offer);
    s->primary_offer = offer;
}
static const struct zwp_primary_selection_device_v1_listener primary_device_listener = {
    .data_offer = primary_offer, .selection = primary_selection
};

void selection_seat(Selection *s, struct wl_seat *seat)
{
    if (!seat) return;
    if (s->manager && !s->device) {
        s->device = wl_data_device_manager_get_data_device(s->manager, seat);
        wl_data_device_add_listener(s->device, &device_listener, s);
    }
    if (s->primary_manager && !s->primary_device) {
        s->primary_device = zwp_primary_selection_device_manager_v1_get_device(s->primary_manager, seat);
        zwp_primary_selection_device_v1_add_listener(s->primary_device, &primary_device_listener, s);
    }
}
void selection_remove(Selection *s)
{
    if (s->source) source_cancel(wl_data_source_get_user_data(s->source), s->source);
    if (s->primary_source) primary_cancel(zwp_primary_selection_source_v1_get_user_data(s->primary_source), s->primary_source);
    if (s->offer) wl_data_offer_destroy(s->offer);
    if (s->primary_offer) zwp_primary_selection_offer_v1_destroy(s->primary_offer);
    if (s->device) wl_data_device_destroy(s->device);
    if (s->primary_device) zwp_primary_selection_device_v1_destroy(s->primary_device);
    s->offer = NULL;
    s->primary_offer = NULL;
    s->device = NULL;
    s->primary_device = NULL;
}
void selection_free(Selection *s)
{
    selection_remove(s);
    if (s->manager) wl_data_device_manager_destroy(s->manager);
    if (s->primary_manager) zwp_primary_selection_device_manager_v1_destroy(s->primary_manager);
    for (int i = 0; i < TRANSFER_COUNT; ++i)
        if (s->transfers[i].fd >= 0) finish(&s->transfers[i]);
    free(s->local);
}

void selection_copy(Selection *s, bool primary, uint32_t serial)
{
    if (!s->local || (primary ? !s->primary_device : !s->device)) return;
    if (s->local_len > SIZE_MAX - sizeof(Payload)) return;
    Payload *p = malloc(sizeof *p + s->local_len);
    if (!p) return;
    p->owner = s;
    p->len = s->local_len;
    memcpy(p->bytes, s->local, p->len);
    if (primary) {
        if (s->primary_source) primary_cancel(zwp_primary_selection_source_v1_get_user_data(s->primary_source), s->primary_source);
        s->primary_source = zwp_primary_selection_device_manager_v1_create_source(s->primary_manager);
        zwp_primary_selection_source_v1_add_listener(s->primary_source, &primary_source_listener, p);
        zwp_primary_selection_source_v1_offer(s->primary_source, mime);
        zwp_primary_selection_source_v1_offer(s->primary_source, plain);
        zwp_primary_selection_device_v1_set_selection(s->primary_device, s->primary_source, serial);
    } else {
        if (s->source) source_cancel(wl_data_source_get_user_data(s->source), s->source);
        s->source = wl_data_device_manager_create_data_source(s->manager);
        wl_data_source_add_listener(s->source, &source_listener, p);
        wl_data_source_offer(s->source, mime);
        wl_data_source_offer(s->source, plain);
        wl_data_device_set_selection(s->device, s->source, serial);
    }
}

void selection_set(Selection *s, char *text, size_t len, uint32_t serial)
{
    if (!text) return;
    free(s->local);
    s->local = text;
    s->local_len = len;
    selection_copy(s, true, serial);
}

void selection_paste(Selection *s, Terminal *t, bool primary)
{
    if (primary && !s->primary_device) {
        if (s->local) terminal_pasteSelection(t, s->local);
        return;
    }
    const char *type = primary ?
        (s->primary_offer ? zwp_primary_selection_offer_v1_get_user_data(s->primary_offer) : NULL) :
        (s->offer ? wl_data_offer_get_user_data(s->offer) : NULL);
    if (!type) return;
    int fds[2];
    if (pipe(fds) < 0) return;
    if (!transfer(s, fds[0], false)) { close(fds[1]); return; }
    if (primary) zwp_primary_selection_offer_v1_receive(s->primary_offer, type, fds[1]);
    else wl_data_offer_receive(s->offer, type, fds[1]);
    close(fds[1]);
}

void selection_poll(Selection *s, struct pollfd *fds)
{
    for (int i = 0; i < TRANSFER_COUNT; ++i)
        fds[i] = (struct pollfd){s->transfers[i].fd, s->transfers[i].sending ? POLLOUT : POLLIN, 0};
}

void selection_dispatch(Selection *s, Terminal *term, const struct pollfd *fds)
{
    for (int i = 0; i < TRANSFER_COUNT; ++i) {
        Transfer *t = &s->transfers[i];
        if (!fds[i].revents || t->fd < 0) continue;
        if (t->sending) {
            size_t left = t->len - t->pos;
            ssize_t n = write(t->fd, t->bytes + t->pos, left < 16384 ? left : 16384);
            if (n > 0) t->pos += (size_t)n;
            if (t->pos == t->len || (n < 0 && errno != EAGAIN && errno != EINTR)) finish(t);
        } else {
            char buf[16384];
            ssize_t n = read(t->fd, buf, sizeof buf);
            if (n == 0) {
                if (t->bytes) { t->bytes[t->len] = 0; terminal_pasteSelection(term, t->bytes); }
                finish(t);
            } else if (n > 0) {
                size_t needed = t->len + (size_t)n + 1;
                const size_t capacity_limit = 64 * 1024 * 1024 + 1; /* trailing NUL */
                if (needed > capacity_limit) { finish(t); continue; }
                if (needed > t->capacity) {
                    size_t capacity = needed * 2;
                    if (capacity > capacity_limit) capacity = capacity_limit;
                    char *bytes = realloc(t->bytes, capacity);
                    if (!bytes) { finish(t); continue; }
                    t->bytes = bytes;
                    t->capacity = capacity;
                }
                memcpy(t->bytes + t->len, buf, (size_t)n);
                t->len += (size_t)n;
            } else if (errno != EAGAIN && errno != EINTR) finish(t);
        }
    }
}
