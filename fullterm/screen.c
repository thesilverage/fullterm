/* Copyright (C) 2026 The Silver Age.
 * Derived from Zutty, Copyright (C) 2020 Tom Szilagyi.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "screen.h"
#include <assert.h>
#include <stdlib.h>
#include <string.h>

static int min(int a, int b) { return a < b ? a : b; }
static int max(int a, int b) { return a > b ? a : b; }

bool cell_equal(Cell a, Cell b)
{
    return a.fg == b.fg && a.bg == b.bg && a.uc_pt == b.uc_pt && a.flags == b.flags;
}

bool point_lt(Point a, Point b) { return a.y < b.y || (a.y == b.y && a.x < b.x); }
bool point_equal(Point a, Point b) { return a.x == b.x && a.y == b.y; }
bool rect_null(Rect r) { return point_equal(r.tl, (Point){-1,-1}) && point_equal(r.br, r.tl); }
void rect_clear(Rect *r) { r->tl = r->br = (Point){-1,-1}; }
Point rect_mid(Rect r) { return (Point){(r.tl.x+r.br.x)/2,(r.tl.y+r.br.y)/2}; }

static void damage(Screen *s, int y)
{
    if (s->damageStart == s->damageEnd) {
        s->damageStart = y;
        s->damageEnd = y + 1;
    } else {
        s->damageStart = min(s->damageStart, y);
        s->damageEnd = max(s->damageEnd, y+1);
    }
}
void screen_expose(Screen *s) { s->damageStart = 0; s->damageEnd = s->nRows; }
void screen_resetDamage(Screen *s) { s->damageStart = s->damageEnd = 0; }

bool screen_init(Screen *s, int cols, int rows, int history, Cell blank)
{
    if (cols < 1 || rows < 1 || history < 0 || cols > UINT16_MAX ||
        rows > UINT16_MAX || history > UINT16_MAX ||
        (size_t)(rows+history) > SIZE_MAX / sizeof(Cell) / (size_t)cols)
        return false;
    size_t count = (size_t)(rows+history)*cols;
    Cell *cells = malloc(count*sizeof *cells);
    if (!cells) return false;
    for (size_t i=0; i<count; ++i) cells[i]=blank;
    *s = (Screen){.cells=cells,.nCols=cols,.nRows=rows,.saveLines=history,
        .marginBottom=rows+history,.blank=blank};
    rect_clear(&s->selection);
    s->cursor.color=0xffffff;
    screen_expose(s);
    return true;
}
void screen_free(Screen *s) { free(s->cells); *s=(Screen){0}; }

/* Full-screen scrolling uses one ring containing visible and history rows.
 * With partial margins, the scrolling region and history are separate rings. */
static int physical(const Screen *s, int y)
{
    if (y < 0 && s->margins) {
        y += s->historyHead;
        if (y < 0) y += s->saveLines;
        return s->nRows+y;
    }
    if (s->margins && (y < s->marginTop || y >= s->marginBottom)) return y;
    y += s->scrollHead-s->marginTop;
    if (y < 0) y += s->nRows+s->saveLines;
    if (y >= s->marginBottom) y -= s->marginBottom-s->marginTop;
    return y;
}
static Cell *row(const Screen *s, int y)
{
    assert(y >= -s->historyRows && y < s->nRows);
    return s->cells+(size_t)physical(s,y)*s->nCols;
}
const Cell *screen_viewRow(const Screen *s, int y) { return row(s,y-s->viewOffset); }

static void repair(Cell *r, int cols, Cell blank)
{
    for (int x=0; x<cols; ++x) {
        if ((r[x].flags & CELL_WIDE) && (x+1==cols || !(r[x+1].flags&CELL_CONT)))
            r[x]=blank;
        if ((r[x].flags & CELL_CONT) && (x==0 || !(r[x-1].flags&CELL_WIDE)))
            r[x]=blank;
    }
}
bool screen_resize(Screen *s, int cols, int rows)
{
    if (cols==s->nCols && rows==s->nRows) return true;
    Screen next;
    if (!screen_init(&next,cols,rows,s->saveLines,s->blank)) return false;
    next.historyRows=s->historyRows;
    next.cursor=s->cursor;
    for (int y=-s->historyRows; y<min(rows,s->nRows); ++y) {
        Cell *dst=row(&next,y);
        memcpy(dst,row(s,y),(size_t)min(cols,s->nCols)*sizeof(Cell));
        repair(dst,cols,s->blank);
    }
    screen_free(s);
    *s=next;
    return true;
}
static bool unwrap(Screen *s)
{
    if (s->scrollHead==s->marginTop && !s->historyHead) return true;
    Screen next;
    if (!screen_init(&next,s->nCols,s->nRows,s->saveLines,s->blank)) return false;
    next.historyRows=s->historyRows;
    for (int y=-s->historyRows; y<s->nRows; ++y)
        memcpy(row(&next,y),row(s,y),(size_t)s->nCols*sizeof(Cell));
    free(s->cells);
    s->cells=next.cells;
    s->scrollHead=s->marginTop=0;
    s->historyHead=0;
    return true;
}
bool screen_setMargins(Screen *s, int top, int bottom)
{
    if (!unwrap(s)) return false;
    s->scrollHead=s->marginTop=top;
    s->marginBottom=bottom;
    s->margins=true;
    screen_expose(s);
    return true;
}
bool screen_resetMargins(Screen *s, int *top, int *bottom)
{
    if (!unwrap(s)) return false;
    s->scrollHead=s->marginTop=*top=0;
    s->marginBottom=s->nRows+s->saveLines;
    *bottom=s->nRows;
    s->margins=false;
    screen_expose(s);
    return true;
}
void screen_getMargins(const Screen *s, int *top, int *bottom)
{
    *top=s->marginTop; *bottom=s->margins?s->marginBottom:s->nRows;
}
void screen_dropScrollbackHistory(Screen *s)
{
    screen_pageToBottom(s);
    s->historyRows=s->historyHead=0;
    rect_clear(&s->selection);
    screen_expose(s);
}
static void invalidate(Screen *s, int y, int start, int end)
{
    Rect sel=screen_snappedSelection(s);
    y+=s->viewOffset;
    if (rect_null(sel) || point_equal(sel.tl,sel.br)) return;
    if (point_lt(sel.tl,(Point){end,y}) && point_lt((Point){start,y},sel.br)) {
        rect_clear(&s->selection);
        screen_expose(s);
    }
}
Cell *screen_getCell(Screen *s, int y, int x)
{
    assert(y>=0 && y<s->nRows && x>=0 && x<s->nCols);
    damage(s,y);
    invalidate(s,y,x,x+1);
    return row(s,y)+x;
}
void screen_fillCells(Screen *s, uint16_t ch, Cell attrs)
{
    attrs.uc_pt=ch;
    for (int y=0; y<s->nRows; ++y)
        for (int x=0; x<s->nCols; ++x) row(s,y)[x]=attrs;
    rect_clear(&s->selection);
    screen_expose(s);
}
void screen_eraseInRow(Screen *s, int y, int x, int count, Cell attrs)
{
    if (!count) return;
    assert(x>=0 && count>0 && x+count<=s->nCols);
    Cell *r=row(s,y);
    if (x>0 && (r[x].flags&CELL_CONT)) { --x; ++count; }
    if (x+count<s->nCols && (r[x+count-1].flags&CELL_WIDE)) ++count;
    assert(x>=0 && x+count<=s->nCols);
    for (int i=x; i<x+count; ++i) r[i]=attrs;
    damage(s,y);
    invalidate(s,y,x,x+count);
}
void screen_shiftRow(Screen *s, int y, int x, int right, int count,
                     bool insert, Cell attrs)
{
    assert(x>=0 && count>=0 && x+count<=right && right<=s->nCols);
    if (!count) return;
    Cell *r=row(s,y);
    int src=insert?x:x+count;
    int dst=insert?x+count:x;
    int len=right-x-count;
    /* Cut any pair split by the source or destination boundaries before
     * shifting. Then erase exactly the vacated cells and repair the row. */
    if (x>0 && (r[x].flags&CELL_CONT)) r[x-1]=r[x]=attrs;
    if (right<s->nCols && (r[right].flags&CELL_CONT)) r[right-1]=r[right]=attrs;
    if (len && (r[src].flags&CELL_CONT)) r[src-1]=r[src]=attrs;
    if (len && (r[src+len-1].flags&CELL_WIDE)) r[src+len-1]=r[src+len]=attrs;
    memmove(r+dst,r+src,(size_t)len*sizeof(Cell));
    int clear=insert?x:right-count;
    for (int i=clear;i<clear+count;++i) r[i]=attrs;
    repair(r,s->nCols,attrs);
    damage(s,y);
    invalidate(s,y,max(0,x-1),min(s->nCols,right+1));
}
void screen_copyRow(Screen *s, int dst, int src, int x, int count)
{
    if (!count) return;
    assert(x>=0 && count>0 && x+count<=s->nCols);
    Cell *d=row(s,dst);
    const Cell *source=row(s,src);
    if (x>0 && (d[x].flags&CELL_CONT)) d[x-1]=s->blank;
    if (x+count<s->nCols && (d[x+count-1].flags&CELL_WIDE)) d[x+count]=s->blank;
    memmove(d+x,source+x,(size_t)count*sizeof(Cell));
    if (d[x].flags&CELL_CONT) d[x]=s->blank;
    if (d[x+count-1].flags&CELL_WIDE) d[x+count-1]=s->blank;
    repair(row(s,dst),s->nCols,s->blank);
    damage(s,dst);
    invalidate(s,dst,x,x+count);
}
void screen_put(Screen *s, int y, int x, Cell cell, bool wide)
{
    Cell *r=row(s,y);
    int end=x+(wide?2:1);
    assert(x>=0 && end<=s->nCols);
    if ((r[x].flags&CELL_CONT) && x>0) r[x-1]=s->blank;
    if ((r[end-1].flags&CELL_WIDE) && end<s->nCols) r[end]=s->blank;
    r[x]=cell;
    if (wide) {
        r[x].flags|=CELL_WIDE;
        /* Retain the reference continuation's colors and character. */
        r[x+1].flags=(r[x+1].flags&~(CELL_WIDE|CELL_CONT))|CELL_CONT;
    }
    damage(s,y);
    invalidate(s,y,max(0,x-1),min(s->nCols,end+1));
}
static void scroll_selection(Screen *s, int delta)
{
    Rect *r=&s->selection;
    if (rect_null(*r)) return;
    int top=s->marginTop, bottom=s->margins?s->marginBottom:s->nRows;
    if (!s->margins || (!top && delta<0)) top=-s->saveLines;
    int last=r->br.y;
    if (!r->rectangular && !r->br.x && last>r->tl.y && s->snapTo!=SNAP_LINE) --last;
    if (last<top || r->tl.y>=bottom) return;
    /* A selection crossing a fixed row cannot move as a unit. */
    if (r->tl.y<top || last>=bottom || r->tl.y+delta<top || last+delta>=bottom)
        rect_clear(r);
    else { r->tl.y+=delta; r->br.y+=delta; }
}
void screen_scrollUp(Screen *s, int count)
{
    scroll_selection(s,-count);
    for (int k=0; k<count; ++k) {
        if (s->margins && !s->marginTop && s->saveLines) {
            memcpy(s->cells+(size_t)(s->nRows+s->historyHead)*s->nCols,
                   row(s,0),(size_t)s->nCols*sizeof(Cell));
            s->historyHead=(s->historyHead+1)%s->saveLines;
            s->historyRows=min(s->historyRows+1,s->saveLines);
        }
        if (++s->scrollHead==s->marginBottom) s->scrollHead=s->marginTop;
    }
    if (!s->margins) s->historyRows=min(s->historyRows+count,s->saveLines);
    screen_expose(s);
}
void screen_scrollDown(Screen *s, int count)
{
    scroll_selection(s,count);
    for (int k=0; k<count; ++k)
        if (--s->scrollHead<s->marginTop) s->scrollHead=s->marginBottom-1;
    if (!s->margins) s->historyRows=max(0,s->historyRows-count);
    screen_expose(s);
}
static void view(Screen *s, int offset)
{
    int delta=offset-s->viewOffset;
    s->cursor.posY+=delta;
    if (!rect_null(s->selection)) {
        s->selection.tl.y+=delta;
        s->selection.br.y+=delta;
    }
    s->viewOffset=offset;
    screen_expose(s);
}
void screen_pageUp(Screen *s,int count) { view(s,min(s->viewOffset+count,s->historyRows)); }
void screen_pageDown(Screen *s,int count) { view(s,max(0,s->viewOffset-count)); }
void screen_pageToBottom(Screen *s) { if (s->viewOffset) view(s,0); }
void screen_setCursorPos(Screen *s,int y,int x)
{
    if (s->cursor.posY>=0 && s->cursor.posY<s->nRows) damage(s,s->cursor.posY);
    s->cursor.posY=y+s->viewOffset; s->cursor.posX=x;
    if (s->cursor.posY>=0 && s->cursor.posY<s->nRows) damage(s,s->cursor.posY);
}
void screen_setCursorStyle(Screen *s,CursorStyle style)
{
    if (style!=s->cursor.style && s->cursor.posY>=0 && s->cursor.posY<s->nRows)
        damage(s,s->cursor.posY);
    s->cursor.style=style;
}

Rect screen_snappedSelection(const Screen *s)
{
    Rect r=s->selection;
    if (rect_null(r)||r.rectangular) return r;
    if (s->snapTo==SNAP_WORD && r.tl.y>=0 && r.tl.y<s->nRows && r.br.y>=0 && r.br.y<s->nRows) {
        const Cell *p=screen_viewRow(s,r.tl.y);
        while (r.tl.x<s->nCols && p[r.tl.x].uc_pt==' ') ++r.tl.x;
        while (r.tl.x>0 && p[r.tl.x-1].uc_pt!=' ') --r.tl.x;
        p=screen_viewRow(s,r.br.y);
        r.br.x=min(r.br.x,s->nCols-1);
        while (r.br.x>0 && p[r.br.x].uc_pt==' ') --r.br.x;
        while (r.br.x<s->nCols && p[r.br.x].uc_pt!=' ') ++r.br.x;
    } else if (s->snapTo==SNAP_LINE) {
        r.tl.x=0; r.br.x=s->nCols;
    }
    return r;
}
size_t utf8_encode(uint32_t cp,unsigned char out[4])
{
    if (cp<0x80) {out[0]=cp; return 1;}
    if (cp<0x800) {out[0]=0xc0|(cp>>6); out[1]=0x80|(cp&63); return 2;}
    if (cp<0x10000) {out[0]=0xe0|(cp>>12); out[1]=0x80|((cp>>6)&63); out[2]=0x80|(cp&63); return 3;}
    out[0]=0xf0|(cp>>18); out[1]=0x80|((cp>>12)&63);
    out[2]=0x80|((cp>>6)&63); out[3]=0x80|(cp&63); return 4;
}
char *screen_selectedUtf8(const Screen *s, size_t *length)
{
    *length=0;
    Rect r=screen_snappedSelection(s);
    if (rect_null(r)||point_equal(r.tl,r.br)) return NULL;
    int first=max(r.tl.y, s->viewOffset-s->historyRows);
    int last=min(r.br.y,s->nRows+s->viewOffset-1);
    if (last<first) return NULL;
    size_t width=(size_t)s->nCols*4+1;
    if ((size_t)(last-first+1)>(SIZE_MAX-1)/width) return NULL;
    char *out=malloc((size_t)(last-first+1)*width+1);
    if (!out) return NULL;
    size_t len=0;
    bool wrap=false;
    for (int y=first; y<=last; ++y) {
        if (y!=first && !wrap) out[len++]='\n';
        int x1=(r.rectangular||y==r.tl.y)?max(0,min(s->nCols,r.tl.x)):0;
        int x2=(r.rectangular||y==r.br.y)?max(0,min(s->nCols,r.br.x)):s->nCols;
        const Cell *p=screen_viewRow(s,y);
        /* The renderer highlights the whole glyph for either half. */
        if (x1<x2 && x1>0 && (p[x1].flags&CELL_CONT)) --x1;
        wrap=false;
        size_t start=len;
        for (int x=x1;x<x2;++x) {
            if (!(p[x].flags&CELL_CONT)) len+=utf8_encode(p[x].uc_pt,(unsigned char *)out+len);
            if (p[x].flags&CELL_WRAP) {wrap=true;break;}
        }
        while (!wrap && len>start && out[len-1]==' ') --len;
    }
    while (len && out[len-1]=='\n') --len;
    out[len]=0;
    *length=len;
    return out;
}
