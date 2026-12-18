/* Copyright (C) 2026 The Silver Age.
 * Derived from Zutty, Copyright (C) 2020 Tom Szilagyi.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef FULLTERM_TERMINAL_H
#define FULLTERM_TERMINAL_H
#include "screen.h"
#include <sys/types.h>

typedef enum {
    Key_NONE, Key_Space, Key_Return, Key_Backspace, Key_Tab, Key_Backtick, Key_Tilde,
    Key_Up, Key_Down, Key_Left, Key_Right,
    Key_Insert, Key_Delete, Key_Home, Key_End, Key_PageUp, Key_PageDown,
    Key_F1, Key_F2, Key_F3, Key_F4, Key_F5, Key_F6, Key_F7, Key_F8, Key_F9, Key_F10, Key_F11, Key_F12,
    Key_F13, Key_F14, Key_F15, Key_F16, Key_F17, Key_F18, Key_F19, Key_F20,
    Key_K0, Key_K1, Key_K2, Key_K3, Key_K4, Key_K5, Key_K6, Key_K7, Key_K8, Key_K9,
    Key_KP_F1, Key_KP_F2, Key_KP_F3, Key_KP_F4,
    Key_KP_Insert, Key_KP_Delete, Key_KP_Up, Key_KP_Down, Key_KP_Left, Key_KP_Right,
    Key_KP_Home, Key_KP_End, Key_KP_PageUp, Key_KP_PageDown, Key_KP_Begin,
    Key_KP_Plus, Key_KP_Minus, Key_KP_Star, Key_KP_Slash, Key_KP_Comma, Key_KP_Dot,
    Key_KP_Space, Key_KP_Equal, Key_KP_Tab, Key_KP_Enter,
    Key_KP_0, Key_KP_1, Key_KP_2, Key_KP_3, Key_KP_4, Key_KP_5, Key_KP_6, Key_KP_7, Key_KP_8, Key_KP_9,
    Key_Print
} VtKey;
typedef enum { Mod_none, Mod_shift, Mod_control, Mod_shift_control, Mod_alt,
    Mod_shift_alt, Mod_control_alt, Mod_shift_control_alt } VtModifier;
typedef enum { Mouse_Disabled, Mouse_X10_Compat, Mouse_VT200,
    Mouse_VT200_ButtonEvent, Mouse_VT200_AnyEvent } MouseTrackingMode;
typedef enum { Enc_Default, Enc_UTF8, Enc_SGR, Enc_URXVT } MouseTrackingEnc;
typedef struct { MouseTrackingMode mode; MouseTrackingEnc enc; bool focusEventMode; } MouseTrackingState;

typedef enum { String_Null, String_DCS, String_OSC } StringState;
typedef enum { State_Normal, State_IgnoreSequence, State_Escape, State_Escape_VT52,
    State_Esc_Ignore, State_Esc_SPC, State_Esc_Hash, State_Esc_Pct,
    State_SelectCharset, State_CSI, State_CSI_priv, State_CSI_Quote, State_CSI_DblQuote,
    State_CSI_Bang, State_CSI_SPC, State_CSI_GT, State_DCS, State_OSC,
    State_VT52_CUP_Arg1, State_VT52_CUP_Arg2 } InputState;
typedef enum { Compat_VT52, Compat_VT100, Compat_VT400 } CompatibilityLevel;
typedef enum { Cursor_ANSI, Cursor_Application } CursorKeyMode;
typedef enum { Keypad_Normal, Keypad_Application } KeypadMode;
typedef enum { Origin_Absolute, Origin_ScrollingRegion } OriginMode;
typedef enum { Col_C80, Col_C132 } ColMode;
typedef enum { Charset_UTF8, Charset_DecSpec, Charset_DecSuppl, Charset_DecUserPref,
    Charset_DecTechn, Charset_IsoLatin1, Charset_IsoUK } Charset;
typedef struct { Charset g[4]; uint8_t gl, gr, ss; } CharsetState;
typedef struct {
    bool isSet, lastCol;
    int posX, posY;
    Cell attrs;
    int fgPalIx, bgPalIx;
    uint32_t rgb_fg, rgb_bg;
    OriginMode originMode;
    CharsetState charsetState;
} SavedCursor;
typedef struct {
    uint32_t unicode;
    bool valid;
    uint8_t remaining;
} Utf8Decoder;
typedef struct {
    uint32_t fg, bg, cr, palette16[16];
    uint8_t opacity; /* Background alpha, 0 through 255. */
    int saveLines, border;
    const char *title;
    bool boldColors, altScrollMode, altSendsEscape;
    uint8_t modifyOtherKeys;
} TerminalOptions;
typedef struct {
    int winPx, winPy, nCols, nRows, glyphPx, glyphPy, ptyFd;
    TerminalOptions opts;
    void (*onOsc)(void *, int, const char *);
    void (*onBell)(void *);
    void *userdata;
    Screen frame_pri, frame_alt, *cf;
    int posX, posY, marginTop, marginBottom;
    bool lastCol;
    Cell attrs;
    uint32_t palette256[256], rgb_fg, rgb_bg;
    int defaultFgPalIx, defaultBgPalIx, fgPalIx, bgPalIx;
    bool hasFocus;
    unsigned char inputBuf[32*1024];
    unsigned char *writeBuf;
    size_t writeLen, writeCap, writePos, writeReplies;
    bool firstRead, failed;
    StringState stringState;
    InputState inputState;
    uint32_t inputOps[32];
    size_t nInputOps;
    bool inputOpsFull, csiStart;
    Utf8Decoder utf8dec;
    char argBuf[4096];
    size_t argLen;
    bool argOverflow;
    unsigned char scsDst, scsMod;
    bool showCursorMode;
    CursorStyle cursorStyle;
    bool altScreenBufferMode, autoWrapMode, autoNewlineMode, keyboardLocked,
         insertMode, bkspSendsDel, localEcho, bracketedPasteMode,
         altScrollMode, altSendsEscape;
    uint8_t modifyOtherKeys;
    bool horizMarginMode;
    int nColsEff, hMargin;
    bool tabStops[65536];
    CompatibilityLevel compatLevel;
    CursorKeyMode cursorKeyMode;
    KeypadMode keypadMode;
    OriginMode originMode;
    ColMode colMode;
    CharsetState charsetState;
    SavedCursor savedCursor_SCO, savedCursor_DEC_pri, savedCursor_DEC_alt, *savedCursor_DEC;
    bool selectUpdatesTop, selectUpdatesLeft;
    MouseTrackingState mouseTrk;
    int mouseX, mouseY;
} Terminal;

TerminalOptions terminal_defaults(void);
/* The terminal owns its screens and queue. The caller owns the PTY fd. */
bool terminal_init(Terminal *t, int glyphPx, int glyphPy, int winPx, int winPy,
                   int ptyFd, TerminalOptions opts);
void terminal_free(Terminal *t);
bool terminal_resize(Terminal *t, int winPx, int winPy);
void terminal_feed(Terminal *t, const unsigned char *input, size_t len);
/* False means end of stream or fatal I/O error. EAGAIN and EINTR are retryable. */
bool terminal_readPty(Terminal *t);
/* False means a fatal write error. Retry pending data on POLLOUT. */
bool terminal_flushPty(Terminal *t);
bool terminal_hasPendingWrite(const Terminal *t);
bool terminal_write(Terminal *t, const void *bytes, size_t len, bool userInput);
bool terminal_key(Terminal *t, VtKey key, VtModifier modifiers, bool userInput, bool numLock);
bool terminal_byte(Terminal *t, uint8_t ch, VtModifier modifiers, bool userInput);
void terminal_pasteSelection(Terminal *t, const char *text);
void terminal_setHasFocus(Terminal *t, bool focus);
void terminal_pageUp(Terminal *t);
void terminal_pageDown(Terminal *t);
void terminal_mouse(Terminal *t, int x, int y, int button, bool release, bool motion, VtModifier mod);
void terminal_mouseWheelUp(Terminal *t);
void terminal_mouseWheelDown(Terminal *t);
void terminal_selectStart(Terminal *t, int x, int y, bool cycle);
void terminal_selectExtend(Terminal *t, int x, int y, bool cycle);
void terminal_selectUpdate(Terminal *t, int x, int y);
/* Caller owns the returned byte array. Its length may include NUL bytes. */
char *terminal_selectFinish(Terminal *t, size_t *len);
void terminal_selectClear(Terminal *t);
void terminal_selectRectangularModeToggle(Terminal *t);
#endif
