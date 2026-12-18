/* Copyright (C) 2026 The Silver Age.
 * fullterm, derived from Zutty by Tom Szilagyi (GPL-3.0-or-later).
 * See LICENSE for the full license.
 */
#ifndef FULLTERM_GRID_H
#define FULLTERM_GRID_H
#include <stdint.h>
#include <stddef.h>
#include "screen.h"

struct font;
struct font *font_open(const char *path, const char *wide_path, int pixels);
struct font *font_open_styles(const char *path, const char *wide_path,
                              const char *bold, const char *italic,
                              const char *bold_italic, int pixels);
int font_width(const struct font *font);
int font_height(const struct font *font);
void screen_draw(struct font *font, const Screen *screen, uint32_t *pixels,
                 int width, int height, size_t stride, int border,
                 uint32_t background, uint8_t opacity, bool show_wraps);
void screen_draw_rows(struct font *font, const Screen *screen, uint32_t *pixels,
                      int width, int height, size_t stride, int border,
                      uint32_t background, uint8_t opacity, bool show_wraps,
                      int first, int end, bool full);
void font_close(struct font *font);
int buffer_layout(int width, int height, int *stride, size_t *bytes);
#endif
