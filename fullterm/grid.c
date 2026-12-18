/* Copyright (C) 2026 The Silver Age.
 * fullterm, derived from Zutty.
 * Copyright (C) 2020 Tom Szilagyi
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * See the file LICENSE for the full license.
 */
#include "grid.h"
#include <ft2build.h>
#include FT_FREETYPE_H
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>

struct glyph {
    uint8_t *mask;
    bool loaded, owned;
};
struct font {
    FT_Library library;
    FT_Face faces[5];
    double ul_top[5], ul_thick[5];
    int width, height, baseline;
    struct glyph glyphs[5][65536];
};

void font_close(struct font *font)
{
    if (!font) return;
    for (int style = 0; style < 5; ++style) {
        for (size_t i = 0; i < 65536; ++i)
            if (font->glyphs[style][i].owned) free(font->glyphs[style][i].mask);
        if (font->faces[style]) FT_Done_Face(font->faces[style]);
    }
    if (font->library) FT_Done_FreeType(font->library);
    free(font);
}

static int load_face(FT_Library lib, const char *path, int pixels, FT_Face *face)
{
    if (FT_New_Face(lib, path, 0, face)) return -1;
    if ((*face)->num_fixed_sizes && !FT_IS_SCALABLE(*face)) {
        int best = 0;
        for (int i = 1; i < (*face)->num_fixed_sizes; ++i)
            if (abs((*face)->available_sizes[i].height - pixels) <
                abs((*face)->available_sizes[best].height - pixels))
                best = i;
        return FT_Select_Size(*face, best);
    }
    return FT_Set_Pixel_Sizes(*face, 0, (unsigned)pixels);
}

struct font *font_open_styles(const char *path, const char *wide_path,
                              const char *bold, const char *italic,
                              const char *bold_italic, int pixels)
{
    struct font *font = calloc(1, sizeof *font);
    if (!font) return NULL;
    const char *paths[] = {path, bold, italic, bold_italic, wide_path};
    if (pixels <= 0 || pixels > 1024 || !path ||
        FT_Init_FreeType(&font->library)) goto fail;
    for (int i = 0; i < 5; ++i)
        if (paths[i] && load_face(font->library, paths[i], pixels, &font->faces[i]))
            goto fail;
    FT_Face face = font->faces[0];
    if (FT_IS_SCALABLE(face)) {
        font->width = pixels * face->max_advance_width / face->units_per_EM;
        font->baseline = pixels * face->ascender / face->units_per_EM;
        font->height = font->baseline - pixels * face->descender / face->units_per_EM;
    } else {
        font->width = (int)(face->size->metrics.max_advance / 64);
        font->baseline = (int)(face->size->metrics.ascender / 64);
        font->height = (int)(face->size->metrics.height / 64);
    }
    if (font->width <= 0 || font->height <= 0 ||
        font->width > 1024 || font->height > 1024)
        goto fail;
    for (int i = 0; i < 5; ++i) {
        FT_Face f = font->faces[i] ? font->faces[i] : face;
        if (f->units_per_EM) {
            font->ul_thick[i] = (double)pixels * f->underline_thickness / f->units_per_EM;
            font->ul_top[i] = font->baseline -
                (double)pixels * f->underline_position / f->units_per_EM -
                font->ul_thick[i] / 2;
        } else {
            font->ul_top[i] = font->height - 1;
            font->ul_thick[i] = 1;
        }
    }
    return font;
fail:
    fprintf(stderr, "fullterm: unable to load font %s\n", path);
    font_close(font);
    return NULL;
}

struct font *font_open(const char *path, const char *wide_path, int pixels)
{
    return font_open_styles(path, wide_path, NULL, NULL, NULL, pixels);
}

int font_width(const struct font *font) { return font->width; }
int font_height(const struct font *font) { return font->height; }

/* Rasterize each glyph on demand once per font size and style. */
static const uint8_t *mask_for(struct font *font, uint16_t code, int style)
{
    if (!code || code == ' ') return NULL;
    struct glyph *glyph = &font->glyphs[style][code];
    if (glyph->loaded) return glyph->mask;
    int width = font->width * (style == 4 ? 2 : 1);
    FT_Face face = font->faces[style];
    FT_UInt index = face ? FT_Get_Char_Index(face, code) : 0;
    if (!index && style > 0 && style < 4) {
        glyph->mask = (uint8_t *)mask_for(font, code, 0);
        glyph->loaded = true;
        return glyph->mask;
    }
    if (!index) {
        face = font->faces[0];
        index = FT_Get_Char_Index(face, 0xfffd);
    }
    glyph->mask = calloc((size_t)width, (size_t)font->height);
    if (!glyph->mask) return NULL;
    glyph->loaded = glyph->owned = true;
    if (FT_Load_Glyph(face, index, FT_LOAD_RENDER)) return glyph->mask;
    FT_GlyphSlot slot = face->glyph;
    FT_Bitmap *bmp = &slot->bitmap;
    int dx = slot->bitmap_left, dy = font->baseline - slot->bitmap_top;
    for (int y = 0; y < (int)bmp->rows; ++y) {
        if (dy + y < 0 || dy + y >= font->height) continue;
        const uint8_t *row = bmp->buffer + (ptrdiff_t)y * bmp->pitch;
        for (int x = 0; x < (int)bmp->width; ++x) {
            if (dx + x < 0 || dx + x >= width) continue;
            unsigned coverage = 0;
            if (bmp->pixel_mode == FT_PIXEL_MODE_MONO)
                coverage = row[x / 8] & (0x80 >> (x % 8)) ? 255 : 0;
            else if (bmp->pixel_mode == FT_PIXEL_MODE_GRAY && bmp->num_grays > 1)
                coverage = (unsigned)row[x] * 255 / (bmp->num_grays - 1);
            glyph->mask[(size_t)(dy + y) * width + dx + x] = (uint8_t)coverage;
        }
    }
    return glyph->mask;
}

static uint32_t blend(uint32_t fg, uint32_t bg, unsigned coverage, unsigned opacity)
{
    unsigned denominator = 255 * 255;
    unsigned remaining = (255 - coverage) * opacity;
    if (coverage == 255) return 0xff000000 | fg;
    if (!coverage && opacity == 255) return 0xff000000 | bg;
    uint32_t pixel = ((coverage * 255 + remaining + 127) / 255) << 24;
    for (unsigned shift = 0; shift <= 16; shift += 8) {
        unsigned f = (fg >> shift) & 255, b = (bg >> shift) & 255;
        pixel |= ((f * coverage * 255 + b * remaining + denominator / 2) / denominator) << shift;
    }
    return pixel;
}

int buffer_layout(int width, int height, int *stride, size_t *bytes)
{
    if (width <= 0 || height <= 0 || width > INT32_MAX / 4)
        return -1;
    *stride = width * 4;
    /* Both buffers and their offsets must fit the signed Wayland pool size. */
    if (height > INT32_MAX / 2 / *stride) return -1;
    *bytes = (size_t)*stride * height;
    return 0;
}

static bool selected(Rect r, int x, int y)
{
    if (rect_null(r) || point_equal(r.tl, r.br)) return false;
    if (r.rectangular)
        return y >= r.tl.y && y <= r.br.y && x >= r.tl.x && x < r.br.x;
    Point p = {x,y};
    return !point_lt(p,r.tl) && point_lt(p,r.br);
}

void screen_draw_rows(struct font *font, const Screen *screen, uint32_t *pixels,
                      int width, int height, size_t stride, int border,
                      uint32_t background, uint8_t opacity, bool show_wraps,
                      int first, int end, bool full)
{
    if (width <= 0 || height <= 0 || stride < (size_t)width ||
        border < 0 || border > INT_MAX / 2) return;
    int rows = (height - border - border) / font->height;
    int cols = (width - border - border) / font->width;
    if (rows < 0) rows = 0;
    if (rows > screen->nRows) rows = screen->nRows;
    if (full) { first = 0; end = rows; }
    if (first < 0) first = 0;
    if (end > rows) end = rows;
    if (!full && first >= end) return;
    uint32_t fill = blend(0, background, 0, opacity);
    int top = full ? 0 : border + first * font->height;
    int bottom = full ? height : border + end * font->height;
    for (int y = top; y < bottom; ++y)
        for (int x = 0; x < width; ++x)
            pixels[(size_t)y * stride + x] = fill;
    Rect selection = screen_snappedSelection(screen);
    Cursor cursor = screen->cursor;
    for (int y = first; y < end; ++y) {
        const Cell *row = screen_viewRow(screen,y);
        for (int x = 0; x < screen->nCols && x < cols; ++x) {
            Cell c = row[x];
            if (c.flags & CELL_CONT) continue;
            bool wide = (c.flags & CELL_WIDE) && x + 1 < screen->nCols &&
                x + 1 < cols && (row[x+1].flags & CELL_CONT);
            int w = font->width * (wide ? 2 : 1);
            int style = wide ? 4 : !!(c.flags & CELL_BOLD) + 2 * !!(c.flags & CELL_ITALIC);
            bool sel = selected(selection,x,y) || (wide && selected(selection,x+1,y));
            unsigned a = c.flags & CELL_DEFAULT_BG ? opacity : 255;
            if (!!(c.flags & CELL_INVERSE) != sel) {
                uint32_t tmp = c.fg; c.fg = c.bg; c.bg = tmp;
            }
            if (sel || (c.flags & CELL_INVERSE)) a = 255;
            bool at_cursor = cursor.posY == y &&
                (cursor.posX == x || (wide && cursor.posX == x+1));
            uint32_t cr = cursor.color == c.bg ? cursor.color ^ 0xffffff : cursor.color;
            if (at_cursor && cursor.style == CS_filled_block) {
                c.fg = c.bg; c.bg = cr; a = 255;
            }
            const uint8_t *mask = c.flags & CELL_CONCEAL ? NULL : mask_for(font,c.uc_pt,style);
            bool visible = !(c.flags & CELL_CONCEAL);
            for (int j = 0; j < font->height; ++j) {
                double top = font->ul_top[style], end = top + font->ul_thick[style];
                unsigned ul = 0;
                if (visible && (c.flags & CELL_UNDERLINE) &&
                    j >= (int)top && j <= (int)end + (end != (int)end)) {
                    double coverage = 1;
                    if (j == (int)end + (end != (int)end))
                        coverage = end - (int)end;
                    if (j == (int)top) coverage -= top - (int)top;
                    if (coverage > 0) ul = (unsigned)(coverage*255+0.5);
                }
                for (int i = 0; i < w; ++i) {
                    unsigned g = mask ? mask[(size_t)j*w+i] : 0;
                    if (wide && !font->faces[4] && visible)
                        g = i > 0 && i < w-1 && j > 0 && j < font->height-1 &&
                            (i == 1 || i == w-2 || j == 1 || j == font->height-2) ? 179 : 0;
                    g += ((255-g)*ul+127)/255;
                    if (visible && (((c.flags & CELL_STRIKE) && j == (font->height-1)*5/8) ||
                        (show_wraps && (c.flags & CELL_WRAP) && i == w-1 && j%2 == 0))) g = 255;
                    uint32_t pixel = blend(c.fg,c.bg,g,a);
                    if (at_cursor && ((cursor.style == CS_hollow_block &&
                        (i == 0 || i == w-1 || j == 0 || j == font->height-1)) ||
                        (cursor.style == CS_underline && j >= font->height-2) ||
                        (cursor.style == CS_bar && i < 2))) pixel = 0xff000000 | cr;
                    pixels[(size_t)(border+y*font->height+j)*stride + border+x*font->width+i] = pixel;
                }
            }
        }
    }
}

void screen_draw(struct font *font, const Screen *screen, uint32_t *pixels,
                 int width, int height, size_t stride, int border,
                 uint32_t background, uint8_t opacity, bool show_wraps)
{
    screen_draw_rows(font, screen, pixels, width, height, stride, border,
                     background, opacity, show_wraps, 0, 0, true);
}
