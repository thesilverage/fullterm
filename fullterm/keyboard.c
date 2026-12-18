/* Copyright (C) 2026 The Silver Age.
 * Key mapping derived from Zutty, Copyright (C) 2020 Tom Szilagyi.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "keyboard.h"

static VtKey terminal_keysym(xkb_keysym_t sym)
{
    if (sym >= XKB_KEY_0 && sym <= XKB_KEY_9) return Key_K0 + sym - XKB_KEY_0;
    if (sym >= XKB_KEY_F1 && sym <= XKB_KEY_F20) return Key_F1 + sym - XKB_KEY_F1;
    if (sym >= XKB_KEY_KP_0 && sym <= XKB_KEY_KP_9) return Key_KP_0 + sym - XKB_KEY_KP_0;
    switch (sym) {
#define KEY(x, v) case XKB_KEY_##x: return Key_##v
    KEY(space, Space); KEY(Return, Return); KEY(BackSpace, Backspace);
    KEY(Tab, Tab); KEY(ISO_Left_Tab, Tab); KEY(grave, Backtick); KEY(asciitilde, Tilde);
    KEY(Up, Up); KEY(Down, Down); KEY(Left, Left); KEY(Right, Right);
    KEY(Insert, Insert); KEY(Delete, Delete); KEY(Home, Home); KEY(End, End);
    KEY(Page_Up, PageUp); KEY(Page_Down, PageDown);
    KEY(KP_F1, KP_F1); KEY(KP_F2, KP_F2); KEY(KP_F3, KP_F3); KEY(KP_F4, KP_F4);
    KEY(KP_Insert, KP_Insert); KEY(KP_Delete, KP_Delete); KEY(KP_Up, KP_Up);
    KEY(KP_Down, KP_Down); KEY(KP_Left, KP_Left); KEY(KP_Right, KP_Right);
    KEY(KP_Home, KP_Home); KEY(KP_End, KP_End); KEY(KP_Page_Up, KP_PageUp);
    KEY(KP_Page_Down, KP_PageDown); KEY(KP_Begin, KP_Begin);
    KEY(KP_Add, KP_Plus); KEY(KP_Subtract, KP_Minus); KEY(KP_Multiply, KP_Star);
    KEY(KP_Divide, KP_Slash); KEY(KP_Separator, KP_Comma); KEY(KP_Decimal, KP_Dot);
    KEY(KP_Space, KP_Space); KEY(KP_Equal, KP_Equal); KEY(KP_Tab, KP_Tab);
    KEY(KP_Enter, KP_Enter);
#undef KEY
    default: return Key_NONE;
    }
}

static bool modifier(struct xkb_state *state, const char *name)
{
    return xkb_state_mod_name_is_active(state, name, XKB_STATE_MODS_EFFECTIVE) > 0;
}

bool keyboard_press(Terminal *t, struct xkb_state *state, xkb_keycode_t code)
{
    xkb_keysym_t sym = xkb_state_key_get_one_sym(state, code);
    VtModifier mod = (modifier(state, XKB_MOD_NAME_SHIFT) ? Mod_shift : 0) |
                     (modifier(state, XKB_MOD_NAME_CTRL) ? Mod_control : 0) |
                     (modifier(state, XKB_MOD_NAME_ALT) ? Mod_alt : 0);
    if (mod == Mod_shift && sym == XKB_KEY_Page_Up) { terminal_pageUp(t); return true; }
    if (mod == Mod_shift && sym == XKB_KEY_Page_Down) { terminal_pageDown(t); return true; }
    bool num = modifier(state, XKB_MOD_NAME_NUM);
    if (!num && sym >= XKB_KEY_KP_0 && sym <= XKB_KEY_KP_9) {
        static const xkb_keysym_t navigation[] = {
            XKB_KEY_KP_Insert, XKB_KEY_KP_End, XKB_KEY_KP_Down, XKB_KEY_KP_Page_Down,
            XKB_KEY_KP_Left, XKB_KEY_KP_Begin, XKB_KEY_KP_Right, XKB_KEY_KP_Home,
            XKB_KEY_KP_Up, XKB_KEY_KP_Page_Up
        };
        sym = navigation[sym - XKB_KEY_KP_0];
    }
    if (!num && sym == XKB_KEY_KP_Decimal) sym = XKB_KEY_KP_Delete;
    VtKey key = terminal_keysym(sym);
    if (key != Key_NONE)
        return terminal_key(t, key, mod, true, num && xkb_state_key_get_utf8(state, code, NULL, 0) == 1);
    char utf8[64];
    int len = xkb_state_key_get_utf8(state, code, utf8, sizeof utf8);
    if (len == 1) return terminal_byte(t, (uint8_t)utf8[0], mod, true);
    if (len > 1 && (size_t)len < sizeof utf8)
        return terminal_write(t, utf8, (size_t)len, true);
    return true;
}
