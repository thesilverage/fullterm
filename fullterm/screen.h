/* Copyright (C) 2026 The Silver Age.
 * Derived from Zutty, Copyright (C) 2020 Tom Szilagyi.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef FULLTERM_SCREEN_H
#define FULLTERM_SCREEN_H
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>

enum {
    CELL_WIDE = 1, CELL_CONT = 2, CELL_BOLD = 4, CELL_ITALIC = 8,
    CELL_UNDERLINE = 16, CELL_INVERSE = 32, CELL_CONCEAL = 64,
    CELL_STRIKE = 128, CELL_WRAP = 256, CELL_DEFAULT_BG = 512
};
typedef struct {
    uint32_t fg, bg;
    uint16_t uc_pt, flags;
} Cell;
typedef struct { int x, y; } Point;
typedef struct { Point tl, br; bool rectangular; } Rect;
typedef enum { CS_hidden, CS_filled_block, CS_hollow_block, CS_underline, CS_bar } CursorStyle;
typedef struct { int posX, posY; uint32_t color; CursorStyle style; } Cursor;
typedef enum { SNAP_CHAR, SNAP_WORD, SNAP_LINE } Snap;
typedef struct {
    Cell *cells;
    int nCols, nRows, saveLines, historyRows, historyHead, scrollHead;
    int marginTop, marginBottom, viewOffset;
    bool margins;
    Cell blank;
    Cursor cursor;
    Rect selection;
    Snap snapTo;
    /* Logical visible row range, end exclusive. */
    int damageStart, damageEnd;
} Screen;

bool cell_equal(Cell a, Cell b);
bool screen_init(Screen *s, int cols, int rows, int history, Cell blank);
void screen_free(Screen *s);
bool screen_resize(Screen *s, int cols, int rows);
void screen_expose(Screen *s);
void screen_resetDamage(Screen *s);
void screen_dropScrollbackHistory(Screen *s);
bool screen_setMargins(Screen *s, int top, int bottom);
bool screen_resetMargins(Screen *s, int *top, int *bottom);
void screen_getMargins(const Screen *s, int *top, int *bottom);
Cell *screen_getCell(Screen *s, int y, int x);
const Cell *screen_viewRow(const Screen *s, int y);
void screen_fillCells(Screen *s, uint16_t ch, Cell attrs);
void screen_eraseInRow(Screen *s, int y, int x, int count, Cell attrs);
void screen_shiftRow(Screen *s, int y, int x, int right, int count, bool insert, Cell attrs);
void screen_copyRow(Screen *s, int dst, int src, int x, int count);
void screen_put(Screen *s, int y, int x, Cell cell, bool wide);
void screen_scrollUp(Screen *s, int count);
void screen_scrollDown(Screen *s, int count);
void screen_pageUp(Screen *s, int count);
void screen_pageDown(Screen *s, int count);
void screen_pageToBottom(Screen *s);
void screen_setCursorPos(Screen *s, int y, int x);
void screen_setCursorStyle(Screen *s, CursorStyle style);
Rect screen_snappedSelection(const Screen *s);
char *screen_selectedUtf8(const Screen *s, size_t *len);
bool rect_null(Rect r);
void rect_clear(Rect *r);
bool point_lt(Point a, Point b);
bool point_equal(Point a, Point b);
Point rect_mid(Rect r);
size_t utf8_encode(uint32_t cp, unsigned char out[4]);
#endif
