/* Copyright (C) 2026 The Silver Age.
 * Derived from Zutty, Copyright (C) 2020 Tom Szilagyi.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#define _XOPEN_SOURCE 700
#include "terminal.h"
#include "pty.h"
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <wchar.h>

static int min(int a,int b) { return a<b?a:b; }
static int max(int a,int b) { return a>b?a:b; }
static uint32_t rgb(unsigned r,unsigned g,unsigned b) {
    return ((r&255)<<16)|((g&255)<<8)|(b&255);
}
typedef struct { VtKey key; const char *input; size_t length; } InputSpec;
#define DEVICE_ID "64;1;9;15;21;22"
   #define ESC "\x1b"
   #define CSI ESC "["
   #define SS3 ESC "O"
   // magic byte to act as a placeholder for the Modifier Code:
   #define MC "\xff"

   static const InputSpec is_modOtherKeys2 [] =
   {
      {Key_K2,          CSI "27;" MC ";50~", 0},
      {Key_K3,          CSI "27;" MC ";51~", 0},
      {Key_K4,          CSI "27;" MC ";52~", 0},
      {Key_K5,          CSI "27;" MC ";53~", 0},
      {Key_K6,          CSI "27;" MC ";54~", 0},
      {Key_K7,          CSI "27;" MC ";55~", 0},
      {Key_K8,          CSI "27;" MC ";56~", 0},
      {Key_Backtick,    CSI "27;" MC ";96~", 0},
      {Key_Tilde,       CSI "27;" MC ";126~", 0},
      {Key_Tab,         CSI "27;" MC ";9~", 0},
      {Key_Return,      CSI "27;" MC ";13~", 0},
      {Key_Space,       CSI "27;" MC ";32~", 0},
      {Key_Backspace,   CSI "27;" MC ";127~", 0},
      {Key_NONE,        NULL, 0},
   };

   static const InputSpec is_Alt [] =
   {                     // UTF-8 encoded:
      {Key_K0,          "\xc2\xb0", 0},
      {Key_K1,          "\xc2\xb1", 0},
      {Key_K2,          "\xc2\xb2", 0},
      {Key_K3,          "\xc2\xb3", 0},
      {Key_K4,          "\xc2\xb4", 0},
      {Key_K5,          "\xc2\xb5", 0},
      {Key_K6,          "\xc2\xb6", 0},
      {Key_K7,          "\xc2\xb7", 0},
      {Key_K8,          "\xc2\xb8", 0},
      {Key_K9,          "\xc2\xb9", 0},
      {Key_Backtick,    "\xc3\xa0", 0},
      {Key_Tilde,       "\xc3\xbe", 0},
      {Key_Backspace,   "\xc3\xbf", 0},
      {Key_NONE,        NULL, 0},
   };

   static const InputSpec is_Alt_altSendsEscape [] =
   {
      {Key_K0,          ESC "0", 0},
      {Key_K1,          ESC "1", 0},
      {Key_K2,          ESC "2", 0},
      {Key_K3,          ESC "3", 0},
      {Key_K4,          ESC "4", 0},
      {Key_K5,          ESC "5", 0},
      {Key_K6,          ESC "6", 0},
      {Key_K7,          ESC "7", 0},
      {Key_K8,          ESC "8", 0},
      {Key_K9,          ESC "9", 0},
      {Key_Backtick,    ESC "`", 0},
      {Key_Tilde,       ESC "~", 0},
      {Key_Backspace,   ESC "\x7f", 0},
      {Key_Space,       ESC " ", 0},
      {Key_Tab,         ESC "\t", 0},
      {Key_Return,      ESC "\n", 0},
      {Key_NONE,        NULL, 0},
   };

   static const InputSpec is_Control_modOtherKeys [] =
   {
      {Key_K0,          CSI "27;" MC ";48~", 0},
      {Key_K1,          CSI "27;" MC ";49~", 0},
      {Key_K9,          CSI "27;" MC ";57~", 0},
      {Key_Tab,         CSI "27;" MC ";9~", 0},
      {Key_NONE,        NULL, 0},
   };

   static const InputSpec is_ControlAlt_altSendsEscape [] =
   {
      {Key_K2,          ESC "\x00", 2},
      {Key_K3,          ESC "\x1b", 2},
      {Key_K4,          ESC "\x1c", 2},
      {Key_K5,          ESC "\x1d", 2},
      {Key_K6,          ESC "\x1e", 2},
      {Key_K7,          ESC "\x1f", 2},
      {Key_K8,          ESC "\x7f", 2},
      {Key_Backtick,    ESC "\x00", 2},
      {Key_Tilde,       ESC "\x1e", 2},
      {Key_Space,       ESC "\x00", 2},
      {Key_NONE,        NULL, 0},
   };

   static const InputSpec is_Control [] =
   {
      {Key_K2,          "\x00", 1},
      {Key_K3,          "\x1b", 1},
      {Key_K4,          "\x1c", 1},
      {Key_K5,          "\x1d", 1},
      {Key_K6,          "\x1e", 1},
      {Key_K7,          "\x1f", 1},
      {Key_K8,          "\x7f", 1},
      {Key_Backtick,    "\x00", 1},
      {Key_Tilde,       "\x1e", 1},
      {Key_Space,       "\x00", 1},
      {Key_NONE,        NULL, 0},
   };

   static const InputSpec is_Shift [] =
   {
      {Key_Tab,         CSI "Z", 0},
      {Key_NONE,        NULL, 0},
   };

   static const InputSpec is_modOtherKeys [] =
   {
      {Key_Return,      CSI "27;" MC ";13~", 0},
      {Key_NONE,        NULL, 0},
   };

   static const InputSpec is_Ansi [] =
   {
      {Key_K0,          "0", 0},
      {Key_K1,          "1", 0},
      {Key_K2,          "2", 0},
      {Key_K3,          "3", 0},
      {Key_K4,          "4", 0},
      {Key_K5,          "5", 0},
      {Key_K6,          "6", 0},
      {Key_K7,          "7", 0},
      {Key_K8,          "8", 0},
      {Key_K9,          "9", 0},
      {Key_Backtick,    "`", 0},
      {Key_Tilde,       "~", 0},
      {Key_Space,       " ", 0},
      {Key_Backspace,   "\x7f", 0},
      {Key_Tab,         "\t", 0},
      {Key_Return,      "\r", 0},
      {Key_Insert,      CSI "2~", 0},
      {Key_Delete,      CSI "3~", 0},
      {Key_PageUp,      CSI "5~", 0},
      {Key_PageDown,    CSI "6~", 0},
      {Key_NONE,        NULL, 0},
   };

   static const InputSpec is_Mod_Ansi [] =
   {
      {Key_Insert,      CSI "2;" MC "~", 0},
      {Key_Delete,      CSI "3;" MC "~", 0},
      {Key_PageUp,      CSI "5;" MC "~", 0},
      {Key_PageDown,    CSI "6;" MC "~", 0},
      {Key_NONE,        NULL, 0},
   };

   static const InputSpec is_Ansi_FunctionKeys [] =
   {
      {Key_F1,          SS3 "P", 0},     {Key_KP_F1,       SS3 "P", 0},
      {Key_F2,          SS3 "Q", 0},     {Key_KP_F2,       SS3 "Q", 0},
      {Key_F3,          SS3 "R", 0},     {Key_KP_F3,       SS3 "R", 0},
      {Key_F4,          SS3 "S", 0},     {Key_KP_F4,       SS3 "S", 0},
      {Key_F5,          CSI "15~", 0},
      {Key_F6,          CSI "17~", 0},
      {Key_F7,          CSI "18~", 0},
      {Key_F8,          CSI "19~", 0},
      {Key_F9,          CSI "20~", 0},
      {Key_F10,         CSI "21~", 0},
      {Key_F11,         CSI "23~", 0},
      {Key_F12,         CSI "24~", 0},
      {Key_F13,         CSI "25~", 0},
      {Key_F14,         CSI "26~", 0},
      {Key_F15,         CSI "28~", 0},
      {Key_F16,         CSI "29~", 0},
      {Key_F17,         CSI "31~", 0},
      {Key_F18,         CSI "32~", 0},
      {Key_F19,         CSI "33~", 0},
      {Key_F20,         CSI "34~", 0},
      {Key_NONE,        NULL, 0},
   };

   static const InputSpec is_Mod_Ansi_FunctionKeys [] =
   {
      {Key_F1,          CSI "1;" MC "P", 0},   {Key_KP_F1,    CSI "1;" MC "P", 0},
      {Key_F2,          CSI "1;" MC "Q", 0},   {Key_KP_F2,    CSI "1;" MC "Q", 0},
      {Key_F3,          CSI "1;" MC "R", 0},   {Key_KP_F3,    CSI "1;" MC "R", 0},
      {Key_F4,          CSI "1;" MC "S", 0},   {Key_KP_F4,    CSI "1;" MC "S", 0},
      {Key_F5,          CSI "15;" MC "~", 0},
      {Key_F6,          CSI "17;" MC "~", 0},
      {Key_F7,          CSI "18;" MC "~", 0},
      {Key_F8,          CSI "19;" MC "~", 0},
      {Key_F9,          CSI "20;" MC "~", 0},
      {Key_F10,         CSI "21;" MC "~", 0},
      {Key_F11,         CSI "23;" MC "~", 0},
      {Key_F12,         CSI "24;" MC "~", 0},
      {Key_F13,         CSI "25;" MC "~", 0},
      {Key_F14,         CSI "26;" MC "~", 0},
      {Key_F15,         CSI "28;" MC "~", 0},
      {Key_F16,         CSI "29;" MC "~", 0},
      {Key_F17,         CSI "31;" MC "~", 0},
      {Key_F18,         CSI "32;" MC "~", 0},
      {Key_F19,         CSI "33;" MC "~", 0},
      {Key_F20,         CSI "34;" MC "~", 0},
      {Key_NONE,        NULL, 0},
   };

   static const InputSpec is_Ansi_KeypadKeys [] =
   {
      {Key_KP_Space,    " ", 0},
      {Key_KP_Tab,      "\t", 0},
      {Key_KP_Enter,    "\r", 0},
      {Key_KP_Star,     "*", 0},
      {Key_KP_Plus,     "+", 0},
      {Key_KP_Comma,    ",", 0},
      {Key_KP_Minus,    "-", 0},
      {Key_KP_Slash,    "/", 0},
      {Key_KP_Delete,   ".", 0},  {Key_KP_Dot,      ".", 0},
      {Key_KP_Insert,   "0", 0},  {Key_KP_0,        "0", 0},
      {Key_KP_End,      "1", 0},  {Key_KP_1,        "1", 0},
      {Key_KP_Down,     "2", 0},  {Key_KP_2,        "2", 0},
      {Key_KP_PageDown, "3", 0},  {Key_KP_3,        "3", 0},
      {Key_KP_Left,     "4", 0},  {Key_KP_4,        "4", 0},
      {Key_KP_Begin,    "5", 0},  {Key_KP_5,        "5", 0},
      {Key_KP_Right,    "6", 0},  {Key_KP_6,        "6", 0},
      {Key_KP_Home,     "7", 0},  {Key_KP_7,        "7", 0},
      {Key_KP_Up,       "8", 0},  {Key_KP_8,        "8", 0},
      {Key_KP_PageUp,   "9", 0},  {Key_KP_9,        "9", 0},
      {Key_KP_Equal,    "=", 0},
      {Key_NONE,        NULL, 0},
   };

   static const InputSpec is_Appl_KeypadKeys [] =
   {
      {Key_KP_Space,    SS3 " ", 0},
      {Key_KP_Tab,      SS3 "I", 0},
      {Key_KP_Enter,    SS3 "M", 0},
      {Key_KP_Star,     SS3 "j", 0},
      {Key_KP_Plus,     SS3 "k", 0},
      {Key_KP_Comma,    SS3 "l", 0},
      {Key_KP_Minus,    SS3 "m", 0},
      {Key_KP_Delete,   SS3 "n", 0},
      {Key_KP_Slash,    SS3 "o", 0},
      {Key_KP_Insert,   SS3 "p", 0},
      {Key_KP_End,      SS3 "q", 0},
      {Key_KP_Down,     SS3 "r", 0},
      {Key_KP_PageDown, SS3 "s", 0},
      {Key_KP_Left,     SS3 "t", 0},
      {Key_KP_Begin,    SS3 "u", 0},
      {Key_KP_Right,    SS3 "v", 0},
      {Key_KP_Home,     SS3 "w", 0},
      {Key_KP_Up,       SS3 "x", 0},
      {Key_KP_PageUp,   SS3 "y", 0},
      {Key_KP_Equal,    SS3 "X", 0},
      {Key_NONE,        NULL, 0},
   };

   static const InputSpec is_Mod_Appl_KeypadKeys [] =
   {
      {Key_KP_Space,    SS3 MC " ", 0},
      {Key_KP_Tab,      SS3 MC "I", 0},
      {Key_KP_Enter,    SS3 MC "M", 0},
      {Key_KP_Star,     SS3 MC "j", 0},
      {Key_KP_Plus,     SS3 MC "k", 0},
      {Key_KP_Comma,    SS3 MC "l", 0},
      {Key_KP_Minus,    SS3 MC "m", 0},
      {Key_KP_Delete,   SS3 MC "n", 0},
      {Key_KP_Slash,    SS3 MC "o", 0},
      {Key_KP_Insert,   SS3 MC "p", 0},
      {Key_KP_End,      SS3 MC "q", 0},
      {Key_KP_Down,     SS3 MC "r", 0},
      {Key_KP_PageDown, SS3 MC "s", 0},
      {Key_KP_Left,     SS3 MC "t", 0},
      {Key_KP_Begin,    SS3 MC "u", 0},
      {Key_KP_Right,    SS3 MC "v", 0},
      {Key_KP_Home,     SS3 MC "w", 0},
      {Key_KP_Up,       SS3 MC "x", 0},
      {Key_KP_PageUp,   SS3 MC "y", 0},
      {Key_KP_Equal,    SS3 MC "X", 0},
      {Key_NONE,        NULL, 0},
   };

   static const InputSpec is_VT52_KeypadKeys [] =
   {
      {Key_KP_Space,    ESC "? ", 0},
      {Key_KP_Tab,      ESC "?I", 0},
      {Key_KP_Enter,    ESC "?M", 0},
      {Key_KP_Star,     ESC "?j", 0},
      {Key_KP_Plus,     ESC "?k", 0},
      {Key_KP_Comma,    ESC "?l", 0},
      {Key_KP_Minus,    ESC "?m", 0},
      {Key_KP_Delete,   ESC "?n", 0},
      {Key_KP_Slash,    ESC "?o", 0},
      {Key_KP_Insert,   ESC "?p", 0},
      {Key_KP_End,      ESC "?q", 0},
      {Key_KP_Down,     ESC "?r", 0},
      {Key_KP_PageDown, ESC "?s", 0},
      {Key_KP_Left,     ESC "?t", 0},
      {Key_KP_Begin,    ESC "?u", 0},
      {Key_KP_Right,    ESC "?v", 0},
      {Key_KP_Home,     ESC "?w", 0},
      {Key_KP_Up,       ESC "?x", 0},
      {Key_KP_PageUp,   ESC "?y", 0},
      {Key_KP_Equal,    ESC "?X", 0},
      {Key_NONE,        NULL, 0},
   };

   static const InputSpec is_VT52_FunctionKeys [] =
   {
      {Key_F1,          ESC "P", 0},      {Key_KP_F1,       ESC "P", 0},
      {Key_F2,          ESC "Q", 0},      {Key_KP_F2,       ESC "Q", 0},
      {Key_F3,          ESC "R", 0},      {Key_KP_F3,       ESC "R", 0},
      {Key_F4,          ESC "S", 0},      {Key_KP_F4,       ESC "S", 0},
      {Key_NONE,        NULL, 0},
   };

   static const InputSpec is_Ansi_CursorKeys [] =
   {
      {Key_Up,          CSI "A", 0},
      {Key_Down,        CSI "B", 0},
      {Key_Right,       CSI "C", 0},
      {Key_Left,        CSI "D", 0},
      {Key_Home,        CSI "H", 0},
      {Key_End,         CSI "F", 0},
      {Key_NONE,        NULL, 0},
   };

   static const InputSpec is_Appl_CursorKeys [] =
   {
      {Key_Up,          SS3 "A", 0},
      {Key_Down,        SS3 "B", 0},
      {Key_Right,       SS3 "C", 0},
      {Key_Left,        SS3 "D", 0},
      {Key_Home,        SS3 "H", 0},
      {Key_End,         SS3 "F", 0},
      {Key_NONE,        NULL, 0},
   };

   static const InputSpec is_Mod_CursorKeys [] =
   {
      {Key_Up,          CSI "1;" MC "A", 0},
      {Key_Down,        CSI "1;" MC "B", 0},
      {Key_Right,       CSI "1;" MC "C", 0},
      {Key_Left,        CSI "1;" MC "D", 0},
      {Key_Home,        CSI "1;" MC "H", 0},
      {Key_End,         CSI "1;" MC "F", 0},
      {Key_NONE,        NULL, 0},
   };

   static const InputSpec is_VT52_CursorKeys [] =
   {
      {Key_Up,          ESC "A", 0},
      {Key_Down,        ESC "B", 0},
      {Key_Right,       ESC "C", 0},
      {Key_Left,        ESC "D", 0},
      {Key_Home,        ESC "H", 0},
      {Key_End,         ESC "F", 0},
      {Key_NONE,        NULL, 0},
   };

   static const InputSpec is_ReturnKey_ANL [] =
   {
      {Key_Return,      "\r\n", 0},
      {Key_KP_Enter,    "\r\n", 0},
      {Key_NONE,        NULL, 0},
   };

   static const InputSpec is_BackspaceKey_BkSp [] =
   {
      {Key_Backspace,   "\b", 0},
      {Key_NONE,        NULL, 0},
   };

   static const InputSpec is_Alt_BackspaceKey_BkSp [] =
   {
      {Key_Backspace,   ESC "\b", 0},
      {Key_NONE,        NULL, 0},
   };

   #undef ESC
   #undef CSI
   #undef SS3

   static uint8_t
   getModifierCode (VtModifier modifiers)
   {
      switch (modifiers)
      {
      case Mod_none:              return 0;
      case Mod_shift:             return 2;
      case Mod_alt:               return 3;
      case Mod_shift_alt:         return 4;
      case Mod_control:           return 5;
      case Mod_shift_control:     return 6;
      case Mod_control_alt:       return 7;
      case Mod_shift_control_alt: return 8;
      }
      return 0;
   }

   /* These tables perform translation of built-in "hard" character sets
    * to 16-bit Unicode points. All sets are defined as 96 characters, even
    * those originally designated by DEC as 94-character sets.
    *
    * These tables are referenced by charCodes (see below).
    */

   // Ref: https://en.wikipedia.org/wiki/DEC_Special_Graphics
   static const uint16_t uc_DecSpec [] =
   {
      0x0020, 0x0021, 0x0022, 0x0023, 0x0024, 0x0025, 0x0026, 0x0027,
      0x0028, 0x0029, 0x002a, 0x002b, 0x002c, 0x002d, 0x002e, 0x002f,
      0x0030, 0x0031, 0x0032, 0x0033, 0x0034, 0x0035, 0x0036, 0x0037,
      0x0038, 0x0039, 0x003a, 0x003b, 0x003c, 0x003d, 0x003e, 0x003f,

      0x0040, 0x0041, 0x0042, 0x0043, 0x0044, 0x0045, 0x0046, 0x0047,
      0x0048, 0x0049, 0x004a, 0x004b, 0x004c, 0x004d, 0x004e, 0x004f,
      0x0050, 0x0051, 0x0052, 0x0053, 0x0054, 0x0055, 0x0056, 0x0057,
      0x0058, 0x0059, 0x005a, 0x005b, 0x005c, 0x005d, 0x005e, 0x005f,

      0x25c6, 0x2592, 0x2409, 0x240c, 0x240d, 0x240a, 0x00b0, 0x00b1,
      0x2424, 0x240b, 0x2518, 0x2510, 0x250c, 0x2514, 0x253c, 0x23ba,
      0x23bb, 0x2500, 0x23bc, 0x23bd, 0x251c, 0x2524, 0x2534, 0x252c,
      0x2502, 0x2264, 0x2265, 0x03c0, 0x2260, 0x00a3, 0x00b7, 0x0020,
   };

   // Ref: https://en.wikipedia.org/wiki/Multinational_Character_Set
   static const uint16_t uc_DecSuppl [] =
   {
      0x0020, 0x00a1, 0x00a2, 0x00a3, 0x0024, 0x00a5, 0x0026, 0x00a7,
      0x00a4, 0x00a9, 0x00aa, 0x00ab, 0x002c, 0x002d, 0x002e, 0x002f,
      0x00b0, 0x00b1, 0x00b2, 0x00b3, 0x0034, 0x00b5, 0x00b6, 0x00b7,
      0x0038, 0x00b9, 0x00ba, 0x00bb, 0x00bc, 0x00bd, 0x003e, 0x00bf,

      0x00c0, 0x00c1, 0x00c2, 0x00c3, 0x00c4, 0x00c5, 0x00c6, 0x00c7,
      0x00c8, 0x00c9, 0x00ca, 0x00cb, 0x00cc, 0x00cd, 0x00ce, 0x00cf,
      0x0050, 0x00d1, 0x00d2, 0x00d3, 0x00d4, 0x00d5, 0x00d6, 0x0152,
      0x00d8, 0x00d9, 0x00da, 0x00db, 0x00dc, 0x0178, 0x005e, 0x00df,

      0x00e0, 0x00e1, 0x00e2, 0x00e3, 0x00e4, 0x00e5, 0x00e6, 0x00e7,
      0x00e8, 0x00e9, 0x00ea, 0x00eb, 0x00ec, 0x00ed, 0x00ee, 0x00ef,
      0x0070, 0x00f1, 0x00f2, 0x00f3, 0x00f4, 0x00f5, 0x00f6, 0x0153,
      0x00f8, 0x00f9, 0x00fa, 0x00fb, 0x00fc, 0x00ff, 0x007e, 0x007f,
   };

   // Ref: https://en.wikipedia.org/wiki/DEC_Technical_Character_Set
   static const uint16_t uc_DecTechn [] =
   {
      0x0020, 0x23b7, 0x250c, 0x2500, 0x2320, 0x2321, 0x2502, 0x23a1,
      0x23a3, 0x23a4, 0x23a6, 0x239b, 0x239d, 0x239e, 0x23a0, 0x23a8,
      0x23ac, 0x0020, 0x0020, 0x0020, 0x0020, 0x0020, 0x0020, 0x0020,
      0x0020, 0x0020, 0x0020, 0x0020, 0x2264, 0x2260, 0x2265, 0x222b,

      0x2234, 0x221d, 0x221e, 0x00f7, 0x0394, 0x2207, 0x03a6, 0x0393,
      0x223c, 0x2243, 0x0398, 0x00d7, 0x039b, 0x21d4, 0x21d2, 0x2261,
      0x03a0, 0x03a8, 0x0020, 0x03a3, 0x0020, 0x0020, 0x221a, 0x03a9,
      0x039e, 0x03a5, 0x2282, 0x2283, 0x2229, 0x222a, 0x2227, 0x2228,

      0x00ac, 0x03b1, 0x03b2, 0x03c7, 0x03b4, 0x03b5, 0x03c6, 0x03b3,
      0x03b7, 0x03b9, 0x03b8, 0x03ba, 0x03bb, 0x0020, 0x03bd, 0x2202,
      0x03c0, 0x03c8, 0x03c1, 0x03c3, 0x03c4, 0x0020, 0x0192, 0x03c9,
      0x03be, 0x03c5, 0x03b6, 0x2190, 0x2191, 0x2192, 0x2193, 0x007f,
   };

   // Ref: https://en.wikipedia.org/wiki/ISO/IEC_8859-1
   static const uint16_t uc_IsoLatin1 [] =
   {
      0x00a0, 0x00a1, 0x00a2, 0x00a3, 0x00a4, 0x00a5, 0x00a6, 0x00a7,
      0x00a8, 0x00a9, 0x00aa, 0x00ab, 0x00ac, 0x00ad, 0x00ae, 0x00af,
      0x00b0, 0x00b1, 0x00b2, 0x00b3, 0x00b4, 0x00b5, 0x00b6, 0x00b7,
      0x00b8, 0x00b9, 0x00ba, 0x00bb, 0x00bc, 0x00bd, 0x00be, 0x00bf,

      0x00c0, 0x00c1, 0x00c2, 0x00c3, 0x00c4, 0x00c5, 0x00c6, 0x00c7,
      0x00c8, 0x00c9, 0x00ca, 0x00cb, 0x00cc, 0x00cd, 0x00ce, 0x00cf,
      0x00d0, 0x00d1, 0x00d2, 0x00d3, 0x00d4, 0x00d5, 0x00d6, 0x00d7,
      0x00d8, 0x00d9, 0x00da, 0x00db, 0x00dc, 0x00dd, 0x00de, 0x00df,

      0x00e0, 0x00e1, 0x00e2, 0x00e3, 0x00e4, 0x00e5, 0x00e6, 0x00e7,
      0x00e8, 0x00e9, 0x00ea, 0x00eb, 0x00ec, 0x00ed, 0x00ee, 0x00ef,
      0x00f0, 0x00f1, 0x00f2, 0x00f3, 0x00f4, 0x00f5, 0x00f6, 0x00f7,
      0x00f8, 0x00f9, 0x00fa, 0x00fb, 0x00fc, 0x00fd, 0x00fe, 0x00ff,
   };

   // Same as ASCII, but with Pound sign (0x00a3 in place of 0x0023)
   static const uint16_t uc_IsoUK [] =
   {
      0x0020, 0x0021, 0x0022, 0x00a3, 0x0024, 0x0025, 0x0026, 0x0027,
      0x0028, 0x0029, 0x002a, 0x002b, 0x002c, 0x002d, 0x002e, 0x002f,
      0x0030, 0x0031, 0x0032, 0x0033, 0x0034, 0x0035, 0x0036, 0x0037,
      0x0038, 0x0039, 0x003a, 0x003b, 0x003c, 0x003d, 0x003e, 0x003f,

      0x0040, 0x0041, 0x0042, 0x0043, 0x0044, 0x0045, 0x0046, 0x0047,
      0x0048, 0x0049, 0x004a, 0x004b, 0x004c, 0x004d, 0x004e, 0x004f,
      0x0050, 0x0051, 0x0052, 0x0053, 0x0054, 0x0055, 0x0056, 0x0057,
      0x0058, 0x0059, 0x005a, 0x005b, 0x005c, 0x005d, 0x005e, 0x005f,

      0x0060, 0x0061, 0x0062, 0x0063, 0x0064, 0x0065, 0x0066, 0x0067,
      0x0068, 0x0069, 0x006a, 0x006b, 0x006c, 0x006d, 0x006e, 0x006f,
      0x0070, 0x0071, 0x0072, 0x0073, 0x0074, 0x0075, 0x0076, 0x0077,
      0x0078, 0x0079, 0x007a, 0x007b, 0x007c, 0x007d, 0x007e, 0x007f,
   };

   static const uint16_t* charCodes [] =
   {
      // Sync this with enumerators of Charset!
      NULL, // Dummy slot for UTF-8 (handled differently)
      uc_DecSpec,
      uc_DecSuppl,
      uc_DecSuppl, // Slot for 'User-preferred supplemental'
      uc_DecTechn,
      uc_IsoLatin1,
      uc_IsoUK
   };

static void resetTerminal(Terminal *t);
static void resetAttrs(Terminal *t);
static void placeGraphicChar(Terminal *t);
static void jumpToPrevTabStop(Terminal *t);
static void jumpToNextTabStop(Terminal *t);
static void esc_HTS(Terminal *t);
static void csi_TBC(Terminal *t);
static void handle_DCS(Terminal *t);
static void handle_OSC(Terminal *t);
static void csi_XTQMODKEYS(Terminal *t);
static void csi_DSR(Terminal *t);
static void esch_DECALN(Terminal *t);
static void setState(Terminal *t, InputState state);
static void switchScreenBufferMode(Terminal *t, bool alt);
static void inputGraphicChar(Terminal *t, unsigned char ch);
static void reply(Terminal *t, const char *text);

static void unhandledInput (Terminal *t, unsigned char ch);
static void resetScreen (Terminal *t);
static void clearScreen (Terminal *t);
static void fillScreen (Terminal *t, uint16_t ch);
static void switchColMode (Terminal *t, ColMode colMode_);
static void normalizeCursorPos (Terminal *t);
static bool isCursorInsideMargins (Terminal *t);
static uint16_t rightEdge (Terminal *t);
static void homeCursor (Terminal *t);
static void eraseRow (Terminal *t, uint16_t pY);
static void eraseRows (Terminal *t, uint16_t startY, uint16_t count);
static void copyRow (Terminal *t, uint16_t dstY, uint16_t srcY);
static void insertRows (Terminal *t, uint16_t startY, uint16_t count);
static void deleteRows (Terminal *t, uint16_t startY, uint16_t count);
static void insertCols (Terminal *t, uint16_t startX, uint16_t count);
static void deleteCols (Terminal *t, uint16_t startX, uint16_t count);
static void inp_LF (Terminal *t);
static void inp_CR (Terminal *t);
static void inp_HT (Terminal *t);
static void showCursor (Terminal *t);
static void hideCursor (Terminal *t);
static void esc_DCS (Terminal *t, unsigned char fin);
static bool esc_IND_keepState (Terminal *t);
static bool esc_IND (Terminal *t);
static void esc_RI (Terminal *t);
static void csi_ecma48_SL (Terminal *t);
static void csi_ecma48_SR (Terminal *t);
static void csi_DECSCUSR (Terminal *t);
static void csi_DECIC (Terminal *t);
static void csi_DECDC (Terminal *t);
static void esc_FI (Terminal *t);
static void esc_BI (Terminal *t);
static void esc_NEL (Terminal *t);
static void csi_SCOSC_SLRM (Terminal *t);
static void csi_SCOSC (Terminal *t);
static void csi_SCORC (Terminal *t);
static void esc_DECSC (Terminal *t);
static void esc_DECRC (Terminal *t);
static void csi_CUU (Terminal *t);
static void csi_CUD (Terminal *t);
static void csi_CUF (Terminal *t);
static void csi_CUB_arg (Terminal *t, int arg);
static void csi_CUB (Terminal *t);
static void csi_CNL (Terminal *t);
static void csi_CPL (Terminal *t);
static void csi_CHA (Terminal *t);
static void csi_HPA (Terminal *t);
static void csi_HPR (Terminal *t);
static void csi_VPA (Terminal *t);
static void csi_VPR (Terminal *t);
static uint16_t originRow (Terminal *t, uint16_t row);
static void csi_CUP (Terminal *t);
static void csi_SU_keepState (Terminal *t, int arg);
static void csi_SU (Terminal *t);
static void csi_SD (Terminal *t);
static void csi_CHT (Terminal *t);
static void csi_CBT (Terminal *t);
static void csi_REP (Terminal *t);
static void csi_ED (Terminal *t);
static void csi_EL (Terminal *t);
static void csi_IL (Terminal *t);
static void csi_DL (Terminal *t);
static void csi_ICH (Terminal *t);
static void csi_DCH (Terminal *t);
static void csi_ECH (Terminal *t);
static void csi_STBM (Terminal *t);
static void csi_SLRM (Terminal *t);
static void csi_SM (Terminal *t);
static void csi_RM (Terminal *t);
static void csi_privSM (Terminal *t);
static void csi_privRM (Terminal *t);
static void setFgFromPalIx (Terminal *t);
static void setBgFromPalIx (Terminal *t);
static void csi_SGR (Terminal *t);
static void csi_priDA (Terminal *t);
static void csi_secDA (Terminal *t);
static void esc_RIS (Terminal *t);
static void csi_DECSTR (Terminal *t);
static void csiq_DECSCL (Terminal *t);
static void csi_XTWINOPS (Terminal *t);
static void csi_XTMODKEYS (Terminal *t);
static Point selectPoint (Terminal *t, int pX, int pY);
#define COLLECT_NUMERIC_PARAMS                                      \
   case '0': case '1': case '2': case '3': case '4':                  \
   case '5': case '6': case '7': case '8': case '9':                  \
      if (!t->inputOpsFull && t->nInputOps) {                        \
         uint32_t *param = &t->inputOps[t->nInputOps - 1];            \
         *param = min(*param * 10 + ch - '0', 65535);                \
      }                                                             \
      break;                                                        \
   case ';':                                                        \
      if (t->nInputOps < 32)                                        \
         t->inputOps[t->nInputOps++] = 0;                            \
      else                                                          \
         t->inputOpsFull = true;                                    \
      break

static void unhandledInput (Terminal *t, unsigned char ch)
{
      switch (t->inputState)
      {
      case State_Escape:
      case State_Escape_VT52:
      case State_Esc_Ignore:
      case State_Esc_SPC:
      case State_Esc_Hash:
      case State_Esc_Pct:
         if ((ch >= '\x20' && ch <= '\x2f') || (ch == '\x7f'))
            setState (t, State_Esc_Ignore);
         else
            setState (t, State_Normal);
         break;
      default:
         if (ch >= '\x40' && ch <= '\x7e') // DEC-STD-070: final chars
            setState (t, State_Normal);
         else
            setState (t, State_IgnoreSequence);
         break;
      }
}

void terminal_pageUp (Terminal *t)
{
      if (t->altScrollMode && t->altScreenBufferMode)
      {
         for (int k = 0; k < (t->marginBottom - t->marginTop) / 2; ++k)
            terminal_key (t, Key_Up, Mod_none, false, false);
      }
      else
      {
         screen_pageUp (t->cf, t->nRows / 2);
         screen_expose (t->cf);
      }
}

void terminal_pageDown (Terminal *t)
{
      if (t->altScrollMode && t->altScreenBufferMode)
      {
         for (int k = 0; k < (t->marginBottom - t->marginTop) / 2; ++k)
            terminal_key (t, Key_Down, Mod_none, false, false);
      }
      else
      {
         screen_pageDown (t->cf, t->nRows / 2);
         screen_expose (t->cf);
      }
}

void terminal_mouseWheelUp (Terminal *t)
{
      if (t->altScrollMode && t->altScreenBufferMode)
      {
         terminal_key (t, Key_Up, Mod_none, false, false);
      }
      else
      {
         screen_pageUp (t->cf, 5);
         screen_expose (t->cf);
      }
}

void terminal_mouseWheelDown (Terminal *t)
{
      if (t->altScrollMode && t->altScreenBufferMode)
      {
         terminal_key (t, Key_Down, Mod_none, false, false);
      }
      else
      {
         screen_pageDown (t->cf, 5);
         screen_expose (t->cf);
      }
}

static void resetScreen (Terminal *t)
{
      t->showCursorMode = true;
      t->cursorStyle = CS_filled_block;
      t->autoWrapMode = true;
      t->autoNewlineMode = false;
      t->keyboardLocked = false;
      t->insertMode = false;
      t->bkspSendsDel = true;
      t->localEcho = false;
      t->bracketedPasteMode = false;

      t->compatLevel = Compat_VT400;
      t->cursorKeyMode = Cursor_ANSI;
      t->keypadMode = Keypad_Normal;
      t->originMode = Origin_Absolute;
      t->charsetState = (CharsetState){.gr=2};

      t->savedCursor_SCO.isSet = false;
      t->savedCursor_DEC->isSet = false;

      t->mouseTrk = (MouseTrackingState){0};

      if ((t->marginTop != 0 || t->marginBottom != t->nRows) &&
          !screen_resetMargins(t->cf,&t->marginTop,&t->marginBottom))
         t->failed = true;
      t->horizMarginMode = false;
      t->hMargin = 0;
      t->nColsEff = t->nCols;

      terminal_selectClear(t);
}

static void clearScreen (Terminal *t)
{
      t->posX = 0;
      t->posY = 0;
      t->lastCol = false;
      fillScreen (t, ' ');
}

static void fillScreen (Terminal *t, uint16_t ch)
{
      screen_fillCells (t->cf, ch, t->attrs);
}

static void switchColMode (Terminal *t, ColMode colMode_)
{
      if (t->colMode == colMode_)
         return;

      resetScreen (t);
      clearScreen (t);


      t->colMode = colMode_;
}

static void normalizeCursorPos (Terminal *t)
{
      if (t->nColsEff < t->posX + 1)
         t->posX = t->nColsEff - 1;

      if (t->nRows < t->posY + 1)
         t->posY = t->nRows - 1;

      t->lastCol = false;
}

static bool isCursorInsideMargins (Terminal *t)
{
      return t->posX >= t->hMargin && t->posX < t->nColsEff &&
             t->posY >= t->marginTop && t->posY < t->marginBottom;
}

static uint16_t rightEdge (Terminal *t)
{
      return t->posX < t->nColsEff ? t->nColsEff : t->nCols;
}

static void homeCursor (Terminal *t)
{
      if (t->originMode == Origin_Absolute)
      {
         t->posX = 0;
         t->posY = 0;
      }
      else
      {
         t->posX = t->hMargin;
         t->posY = t->marginTop;
      }
      t->lastCol = false;
}

static void eraseRow (Terminal *t, uint16_t pY)
{
      screen_eraseInRow (t->cf, pY, t->hMargin, t->nColsEff - t->hMargin, t->attrs);
}

static void eraseRows (Terminal *t, uint16_t startY, uint16_t count)
{
      for (int pY = startY; pY < startY + count; ++pY)
         eraseRow (t, pY);
}

static void copyRow (Terminal *t, uint16_t dstY, uint16_t srcY)
{
      screen_copyRow (t->cf, dstY, srcY, t->hMargin, t->nColsEff - t->hMargin);
}

static void insertRows (Terminal *t, uint16_t startY, uint16_t count)
{
      for (int pY = t->marginBottom - count - 1; pY >= startY; --pY)
      {
         copyRow (t, pY + count, pY);
         if (!pY) break;
      }

      for (int pY = startY; pY < startY + count; ++pY)
         eraseRow (t, pY);
}

static void deleteRows (Terminal *t, uint16_t startY, uint16_t count)
{
      for (int pY = startY; pY < t->marginBottom - count; ++pY)
         copyRow (t, pY, pY + count);

      for (int pY = t->marginBottom - count; pY < t->marginBottom; ++pY)
         eraseRow (t, pY);
}

static void insertCols (Terminal *t, uint16_t startX, uint16_t count)
{
      for (int r = t->marginTop; r < t->marginBottom; ++r)
      {
         screen_shiftRow(t->cf,r,startX,t->nColsEff,count,true,t->attrs);
      }
}

static void deleteCols (Terminal *t, uint16_t startX, uint16_t count)
{
      for (int r = t->marginTop; r < t->marginBottom; ++r)
      {
         screen_shiftRow(t->cf,r,startX,t->nColsEff,count,false,t->attrs);
      }
}

static void inp_LF (Terminal *t)
{
      if (esc_IND (t))
      {
         Cell eraseAttrs = t->attrs;
         eraseAttrs.flags &= ~CELL_INVERSE;
         eraseAttrs.flags &= ~CELL_CONCEAL;
         eraseAttrs.flags &= ~CELL_STRIKE;
         screen_eraseInRow (t->cf, t->posY, t->posX, rightEdge (t) - t->posX, eraseAttrs);
      }
}

static void inp_CR (Terminal *t)
{
      if (t->originMode == Origin_Absolute && t->posX < t->hMargin)
         t->posX = 0;
      else
         t->posX = t->hMargin;
      t->lastCol = false;
}

static void inp_HT (Terminal *t)
{
      if (t->posX < rightEdge (t) - 1)
         jumpToNextTabStop (t);
}

static void showCursor (Terminal *t)
{
      if (t->showCursorMode && t->inputState == State_Normal)
      {
         screen_setCursorPos (t->cf, t->posY, t->posX);

         CursorStyle cs = t->cursorStyle;
         if (!t->hasFocus && t->cursorStyle == CS_filled_block)
            cs = CS_hollow_block;
         screen_setCursorStyle (t->cf, cs);
      }
}

static void hideCursor (Terminal *t)
{
      screen_setCursorStyle (t->cf, CS_hidden);
}

static void esc_DCS (Terminal *t, unsigned char fin)
{
      uint8_t ix = 0;
      bool cs96 = false;
      switch (t->scsDst)
      {
      case '(': ix = 0; break;
      case ')': ix = 1; break;
      case '*': ix = 2; break;
      case '+': ix = 3; break;
      case '-': ix = 1; cs96 = true; break;
      case '.': ix = 2; cs96 = true; break;
      case '/': ix = 3; cs96 = true; break;
      }

      Charset cs = Charset_UTF8;
      switch (fin)
      {
      case 'A': cs = cs96 ? Charset_IsoLatin1 : Charset_IsoUK; break;
      case 'B': cs = Charset_UTF8; break;
      case '0': cs = Charset_DecSpec; break;
      case '5':
         if (t->scsMod == '%')
            cs = Charset_DecSuppl;
         break;
      case '<': cs = Charset_DecUserPref; break;
      case '>': cs = Charset_DecTechn; break;
      }

      t->charsetState.g [ix] = cs;
      setState (t, State_Normal);
}

static bool esc_IND_keepState (Terminal *t)
{
      bool scrolled = false;
      if (t->posY == t->marginBottom - 1)
      {
         csi_SU_keepState (t, 1);
         scrolled = true;
      }
      else if (t->posY < t->nRows - 1)
      {
         ++t->posY;
         t->lastCol = false;
      }
      return scrolled;
}

static bool esc_IND (Terminal *t)
{
      bool rv = esc_IND_keepState (t);
      setState (t, State_Normal);
      return rv;
}

static void esc_RI (Terminal *t)
{
      if (t->posY == t->marginTop)
      {
         t->nInputOps = 1;
         t->inputOps [0] = 1;
         csi_SD (t);
      }
      else if (t->posY > 0)
      {
         --t->posY;
         t->lastCol = false;
      }
      setState (t, State_Normal);
}

static void csi_ecma48_SL (Terminal *t)
{
      int arg = t->inputOps [0] ? t->inputOps [0] : 1u;
      arg = min (arg, t->nColsEff - t->hMargin);
      deleteCols (t, t->hMargin, arg);
      setState (t, State_Normal);
}

static void csi_ecma48_SR (Terminal *t)
{
      int arg = t->inputOps [0] ? t->inputOps [0] : 1u;
      arg = min (arg, t->nColsEff - t->hMargin);
      insertCols (t, t->hMargin, arg);
      setState (t, State_Normal);
}

static void csi_DECSCUSR (Terminal *t)
{
      int arg = t->inputOps [0] ? t->inputOps [0] : 1u;

      switch (arg)
      {
      case 3: case 4: t->cursorStyle = CS_underline; break;
      case 5: case 6: t->cursorStyle = CS_bar; break;
      default: t->cursorStyle = CS_filled_block; break;
      }
      setState (t, State_Normal);
}

static void csi_DECIC (Terminal *t)
{
      int arg = t->inputOps [0] ? t->inputOps [0] : 1u;
      if (isCursorInsideMargins (t))
      {
         arg = min (arg, t->nColsEff - t->posX);
         insertCols (t, t->posX, arg);
      }
      setState (t, State_Normal);
}

static void csi_DECDC (Terminal *t)
{
      int arg = t->inputOps [0] ? t->inputOps [0] : 1u;
      if (isCursorInsideMargins (t))
      {
         arg = min (arg, t->nColsEff - t->posX);
         deleteCols (t, t->posX, arg);
      }
      setState (t, State_Normal);
}

static void esc_FI (Terminal *t)
{
      t->nInputOps = 1;
      t->inputOps [0] = 1;
      if (t->posX == t->nColsEff - 1)
         csi_ecma48_SL (t);
      else if (t->posX < rightEdge (t) - 1)
         csi_CUF (t);
      setState (t, State_Normal);
}

static void esc_BI (Terminal *t)
{
      t->nInputOps = 1;
      t->inputOps [0] = 1;
      if (t->posX > t->hMargin)
         csi_CUB (t);
      else
         csi_ecma48_SR (t);
      setState (t, State_Normal);
}

static void esc_NEL (Terminal *t)
{
      esc_IND (t);
      inp_CR (t);
      setState (t, State_Normal);
}

static void csi_SCOSC_SLRM (Terminal *t)
{
      if (t->horizMarginMode)
         csi_SLRM (t);
      else
         csi_SCOSC (t);
}

static void csi_SCOSC (Terminal *t)
{
      t->savedCursor_SCO.posX = t->posX;
      t->savedCursor_SCO.posY = t->posY;
      t->savedCursor_SCO.isSet = true;
      setState (t, State_Normal);
}

static void csi_SCORC (Terminal *t)
{
      if (t->savedCursor_SCO.isSet)
      {
         t->posX = t->savedCursor_SCO.posX;
         t->posY = t->savedCursor_SCO.posY;
         normalizeCursorPos (t);
      }
      setState (t, State_Normal);
}

static void esc_DECSC (Terminal *t)
{
      t->savedCursor_DEC->posX = t->posX;
      t->savedCursor_DEC->posY = t->posY;
      t->savedCursor_DEC->lastCol = t->lastCol;
      t->savedCursor_DEC->attrs = t->attrs;
      t->savedCursor_DEC->fgPalIx = t->fgPalIx;
      t->savedCursor_DEC->bgPalIx = t->bgPalIx;
      t->savedCursor_DEC->rgb_fg = t->rgb_fg;
      t->savedCursor_DEC->rgb_bg = t->rgb_bg;
      t->savedCursor_DEC->originMode = t->originMode;
      t->savedCursor_DEC->charsetState = t->charsetState;
      t->savedCursor_DEC->isSet = true;
      setState (t, State_Normal);
}

static void esc_DECRC (Terminal *t)
{
      if (t->savedCursor_DEC->isSet)
      {
         t->posX = t->savedCursor_DEC->posX;
         t->posY = t->savedCursor_DEC->posY;
         normalizeCursorPos (t);
         t->lastCol = t->savedCursor_DEC->lastCol;
         t->attrs = t->savedCursor_DEC->attrs;
         t->fgPalIx = t->savedCursor_DEC->fgPalIx;
         t->bgPalIx = t->savedCursor_DEC->bgPalIx;
         t->rgb_fg = t->savedCursor_DEC->rgb_fg;
         t->rgb_bg = t->savedCursor_DEC->rgb_bg;
         t->originMode = t->savedCursor_DEC->originMode;
         t->charsetState = t->savedCursor_DEC->charsetState;
      }
      setState (t, State_Normal);
}

static void csi_CUU (Terminal *t)
{
      uint16_t arg = t->inputOps [0] ? t->inputOps [0] : 1;
      if (t->posY >= t->marginTop)
         arg = min ((int)arg, t->posY - t->marginTop);
      else
         arg = min (arg, t->posY);
      t->posY -= arg;
      t->lastCol = false;
      setState (t, State_Normal);
}

static void csi_CUD (Terminal *t)
{
      int arg = t->inputOps [0] ? t->inputOps [0] : 1;
      if (t->posY < t->marginBottom)
         arg = min (arg, t->marginBottom - t->posY - 1);
      else
         arg = min (arg, t->nRows - t->posY - 1);
      t->posY += arg;
      t->lastCol = false;
      setState (t, State_Normal);
}

static void csi_CUF (Terminal *t)
{
      int arg = t->inputOps [0] ? t->inputOps [0] : 1;
      arg = min (arg, rightEdge (t) - t->posX - 1);
      t->posX += arg;
      t->lastCol = false;
      setState (t, State_Normal);
}

static void csi_CUB_arg (Terminal *t, int arg)
{
      if (t->posX >= t->hMargin)
         arg = min (arg, t->posX - t->hMargin);
      else
         arg = min (arg, (int)t->posX);
      if (t->posX == t->nColsEff)
         arg = min (arg + 1, (int)t->posX);
      t->posX -= arg;
      t->lastCol = false;
}

static void csi_CUB (Terminal *t)
{
      csi_CUB_arg (t, t->inputOps [0] ? t->inputOps [0] : 1);
      setState (t, State_Normal);
}

static void csi_CNL (Terminal *t)
{
      csi_CUD (t);
      inp_CR (t);
      setState (t, State_Normal);
}

static void csi_CPL (Terminal *t)
{
      csi_CUU (t);
      inp_CR (t);
      setState (t, State_Normal);
}

static void csi_CHA (Terminal *t)
{
      uint16_t col = t->inputOps [0] ? t->inputOps [0] : 1;
      col = max ((uint16_t)1, min (col, t->nCols));
      t->posX = col - 1;
      t->lastCol = false;
      setState (t, State_Normal);
}

static void csi_HPA (Terminal *t)
{
      csi_CHA (t);
      setState (t, State_Normal);
}

static void csi_HPR (Terminal *t)
{
      int arg = t->inputOps [0] ? t->inputOps [0] : 1;
      t->inputOps [0] = min (t->posX + arg + 1, (int)t->nCols);
      csi_CHA (t);
      setState (t, State_Normal);
}

static void csi_VPA (Terminal *t)
{
      t->posY = originRow (t, t->inputOps [0] ? t->inputOps [0] : 1);
      t->lastCol = false;
      setState (t, State_Normal);
}

static void csi_VPR (Terminal *t)
{
      int row = t->inputOps [0] ? t->inputOps [0] : 1;
      row += t->posY + 1;
      row = min (row, (int)t->nRows);
      t->posY = row - 1;
      t->lastCol = false;
      setState (t, State_Normal);
}

static uint16_t originRow (Terminal *t, uint16_t row)
{
      switch (t->originMode)
      {
      case Origin_Absolute:
         row = max ((uint16_t)1, min (row, t->nRows)) - 1;
         break;
      case Origin_ScrollingRegion:
         row = max (1, min ((int)row, t->marginBottom - t->marginTop)) - 1;
         row += t->marginTop;
         break;
      }
      return row;
}

static void csi_CUP (Terminal *t)
{
      uint16_t row = t->inputOps [0] ? t->inputOps [0] : 1;
      uint16_t col = (t->nInputOps > 1 && t->inputOps [1]) ? t->inputOps [1] : 1;
      col = max ((uint16_t)1, min (col, t->nCols)) - 1;

      t->posX = col;
      t->posY = originRow (t, row);
      t->lastCol = false;
      setState (t, State_Normal);
}

static void csi_SU_keepState (Terminal *t, int arg)
{
      arg = min (arg, t->marginBottom - t->marginTop);
      if (t->horizMarginMode)
      {
         deleteRows (t, t->marginTop, arg);
      }
      else
      {
         screen_scrollUp (t->cf, arg);
         eraseRows (t, t->marginBottom - arg, arg);
         t->lastCol = false;
      }
}

static void csi_SU (Terminal *t)
{
      csi_SU_keepState(t,t->inputOps[0]?t->inputOps[0]:1);
      setState(t,State_Normal);
}

static void csi_SD (Terminal *t)
{
      uint16_t arg = t->inputOps [0] ? t->inputOps [0] : 1;
      arg = min ((int)arg, t->marginBottom - t->marginTop);
      if (t->horizMarginMode)
      {
         insertRows (t, t->marginTop, arg);
      }
      else
      {
         screen_scrollDown (t->cf, arg);
         eraseRows (t, t->marginTop, arg);
         t->lastCol = false;
      }
      setState (t, State_Normal);
}

static void csi_CHT (Terminal *t)
{
      uint16_t arg = t->inputOps [0] ? t->inputOps [0] : 1;
      if (arg == 1)
         inp_HT (t);
      else
         for (int k = 0; k < arg; ++k)
            jumpToNextTabStop (t);
      setState (t, State_Normal);
}

static void csi_CBT (Terminal *t)
{
      uint16_t arg = t->inputOps [0] ? t->inputOps [0] : 1;
      for (uint16_t k = 0; k < arg; ++k)
         jumpToPrevTabStop (t);

      setState (t, State_Normal);
}

static void csi_REP (Terminal *t)
{
      uint16_t arg = t->inputOps [0] ? t->inputOps [0] : 1;
      for (int k = 0; k < arg; ++k)
         placeGraphicChar (t);
      t->utf8dec.unicode = ' ';
      setState (t, State_Normal);
}

static void csi_ED (Terminal *t)
{
      // N.B.: ED and EL are not limited by the left/right margins
      t->lastCol = false;
      switch (t->inputOps [0])
      {
      case 0: // clear from cursor to end of screen
         screen_eraseInRow (t->cf, t->posY, t->posX, t->nCols - t->posX, t->attrs);
         for (int pY = t->posY + 1; pY < t->nRows; ++pY)
            screen_eraseInRow (t->cf, pY, 0, t->nCols, t->attrs);
         break;
      case 1: // clear from beginning of screen to cursor
         for (int pY = 0; pY < t->posY; ++pY)
            screen_eraseInRow (t->cf, pY, 0, t->nCols, t->attrs);
         screen_eraseInRow (t->cf, t->posY, 0, t->posX + 1, t->attrs);
         break;
      case 3: // clear entire screen including scrollback buffer (xterm)
         screen_dropScrollbackHistory (t->cf);
         // fallthrough
      case 2: // clear entire screen
         for (int pY = 0; pY < t->nRows; ++pY)
            screen_eraseInRow (t->cf, pY, 0, t->nCols, t->attrs);
         break;
      default:
         break;
      }
      setState (t, State_Normal);
}

static void csi_EL (Terminal *t)
{
      t->lastCol = false;
      switch (t->inputOps [0])
      {
      case 0: // clear from cursor to end of line
         screen_eraseInRow (t->cf, t->posY, t->posX, t->nCols - t->posX, t->attrs);
         break;
      case 1: // clear from cursor to beginning of line
         screen_eraseInRow (t->cf, t->posY, 0, t->posX + 1, t->attrs);
         break;
      case 2: // clear entire line
         screen_eraseInRow (t->cf, t->posY, 0, t->nCols, t->attrs);
         break;
      default:
         break;
      }
      setState (t, State_Normal);
}

static void csi_IL (Terminal *t)
{
      if (isCursorInsideMargins (t))
      {
         int arg = t->inputOps [0] ? t->inputOps [0] : 1;
         arg = min (arg, t->marginBottom - t->posY);
         insertRows (t, t->posY, arg);
         inp_CR (t);
      }
      setState (t, State_Normal);
}

static void csi_DL (Terminal *t)
{
      if (isCursorInsideMargins (t))
      {
         int arg = t->inputOps [0] ? t->inputOps [0] : 1;
         arg = min (arg, t->marginBottom - t->posY);
         deleteRows (t, t->posY, arg);
         inp_CR (t);
      }
      setState (t, State_Normal);
}

static void csi_ICH (Terminal *t)
{
      if (isCursorInsideMargins (t))
      {
         uint32_t arg = t->inputOps [0] ? t->inputOps [0] : 1;
         uint32_t len = t->nColsEff - t->posX;
         arg = min (arg, len);
         len -= arg;

         if (len > 0 && (screen_getCell (t->cf, t->posY, t->posX + arg + len - 1)->flags & CELL_WRAP))
         {
            // maintain wrap bit invariance at EOL
            screen_getCell (t->cf, t->posY, t->posX + arg + len - 1)->flags &= ~CELL_WRAP;
            screen_getCell (t->cf, t->posY, t->posX + len - 1)->flags  |= CELL_WRAP;
         }

         screen_shiftRow(t->cf,t->posY,t->posX,t->nColsEff,arg,true,t->attrs);
      }
      t->lastCol = false;
      setState (t, State_Normal);
}

static void csi_DCH (Terminal *t)
{
      if (isCursorInsideMargins (t))
      {
         uint32_t arg = t->inputOps [0] ? t->inputOps [0] : 1;
         uint32_t len = t->nColsEff - t->posX;
         arg = min (arg, len);
         screen_shiftRow(t->cf,t->posY,t->posX,t->nColsEff,arg,false,t->attrs);
      }
      t->lastCol = false;
      setState (t, State_Normal);
}

static void csi_ECH (Terminal *t)
{
      uint32_t arg = t->inputOps [0] ? t->inputOps [0] : 1;
      uint32_t len = rightEdge (t) - t->posX;
      arg = min (arg, len);
      screen_eraseInRow (t->cf, t->posY, t->posX, arg, t->attrs);
      t->lastCol = false;
      setState (t, State_Normal);
}

static void csi_STBM (Terminal *t)
{
      // a missing or zero parameter means the edge of the screen
      int newMarginTop = t->inputOps [0] > 0 ? t->inputOps [0] - 1 : 0;
      int newMarginBottom =
         (t->nInputOps > 1 && t->inputOps [1] > 0) ? (int)t->inputOps [1] : t->nRows;

      if (newMarginBottom >= newMarginTop + 2 && newMarginBottom <= t->nRows &&
          (newMarginTop != t->marginTop || newMarginBottom != t->marginBottom))
      {
         t->marginTop = newMarginTop;
         t->marginBottom = newMarginBottom;
         if (t->marginTop == 0 && t->marginBottom == t->nRows)
         {
            if (!screen_resetMargins (t->cf, &t->marginTop, &t->marginBottom)) t->failed = true;
         }
         else
            if (!screen_setMargins (t->cf, t->marginTop, t->marginBottom)) t->failed = true;
      }

      homeCursor (t);
      setState (t, State_Normal);
}

static void csi_SLRM (Terminal *t)
{
      // a missing or zero parameter means the edge of the screen
      int newMarginLeft = t->inputOps [0] > 0 ? t->inputOps [0] - 1 : 0;
      int newMarginRight =
         (t->nInputOps > 1 && t->inputOps [1] > 0) ? (int)t->inputOps [1] : t->nCols;

      if (newMarginRight >= newMarginLeft + 2 && newMarginRight <= t->nCols &&
          (newMarginLeft != t->hMargin || newMarginRight != t->nColsEff))
      {
         t->hMargin = newMarginLeft;
         t->nColsEff = newMarginRight;
      }

      homeCursor (t);
      setState (t, State_Normal);
}

static void csi_SM (Terminal *t)
{
      for (size_t k = 0; k < t->nInputOps; ++k)
      {
         uint32_t arg = t->inputOps[k];

         switch (arg)
         {
         case 2: t->keyboardLocked = true; break;
         case 4: t->insertMode = true; break;
         case 12: t->localEcho = false; break;
         case 20: t->autoNewlineMode = true; break;
         default:
            break;
         }
      }
      setState (t, State_Normal);
}

static void csi_RM (Terminal *t)
{
      for (size_t k = 0; k < t->nInputOps; ++k)
      {
         uint32_t arg = t->inputOps[k];

         switch (arg)
         {
         case 2: t->keyboardLocked = false; break;
         case 4: t->insertMode = false; break;
         case 12: t->localEcho = true; break;
         case 20: t->autoNewlineMode = false; break;
         default:
            break;
         }
      }
      setState (t, State_Normal);
}

static void csi_privSM (Terminal *t)
{
      size_t count=t->nInputOps;
      uint32_t params[32];
      memcpy(params,t->inputOps,count*sizeof *params);
      for (size_t k = 0; k < count; ++k)
      {
         if (t->failed) break;
         uint32_t arg = params[k];

         switch (arg)
         {
         case 1: t->cursorKeyMode = Cursor_Application; break;
         case 2:
            t->charsetState = (CharsetState){.gr=2};
            t->compatLevel = Compat_VT400;
            break;
         case 3: switchColMode (t, Col_C132); break;

         case 6: t->originMode = Origin_ScrollingRegion; homeCursor (t); break;
         case 7: t->autoWrapMode = true; break;

         case 9: t->mouseTrk.mode = Mouse_X10_Compat; break;

         case 25: t->showCursorMode = true; break;
         case 47: switchScreenBufferMode (t, true);  break;
         case 67: t->bkspSendsDel = false; break;
         case 69: t->horizMarginMode = true; t->hMargin = 0; t->nColsEff = t->nCols; break;
         case 1000: t->mouseTrk.mode = Mouse_VT200; break;

         case 1002: t->mouseTrk.mode = Mouse_VT200_ButtonEvent; break;
         case 1003: t->mouseTrk.mode = Mouse_VT200_AnyEvent; break;
         case 1004: t->mouseTrk.focusEventMode = true; break;
         case 1005: t->mouseTrk.enc = Enc_UTF8; break;
         case 1006: t->mouseTrk.enc = Enc_SGR; break;
         case 1007: t->altScrollMode = true; break;
         case 1015: t->mouseTrk.enc = Enc_URXVT; break;
         case 1036: case 1039: t->altSendsEscape = true; break;
         case 1047: switchScreenBufferMode (t, true); break;
         case 1048: esc_DECSC (t); break;
         case 1049: esc_DECSC (t); switchScreenBufferMode (t, true); break;
         case 2004: t->bracketedPasteMode = true; break;
         default:
            break;
         }
      }
      setState (t, State_Normal);
}

static void csi_privRM (Terminal *t)
{
      size_t count=t->nInputOps;
      uint32_t params[32];
      memcpy(params,t->inputOps,count*sizeof *params);
      for (size_t k = 0; k < count; ++k)
      {
         if (t->failed) break;
         uint32_t arg = params[k];

         switch (arg)
         {
         case 1: t->cursorKeyMode = Cursor_ANSI; break;
         case 2:
            t->charsetState = (CharsetState){.gr=2};
            t->compatLevel = Compat_VT52;
            break;
         case 3: switchColMode (t, Col_C80); break;

         case 6: t->originMode = Origin_Absolute; homeCursor (t); break;
         case 7: t->autoWrapMode = false; break;

         case 9: case 1000: case 1002: case 1003:
            t->mouseTrk.mode = Mouse_Disabled; break;

         case 25: t->showCursorMode = false; break;
         case 47: switchScreenBufferMode (t, false); break;
         case 67: t->bkspSendsDel = true; break;
         case 69: t->horizMarginMode = false; t->hMargin = 0; t->nColsEff = t->nCols; break;

         case 1004: t->mouseTrk.focusEventMode = false; break;
         case 1005: case 1006: case 1015:
            t->mouseTrk.enc = Enc_Default; break;
         case 1007: t->altScrollMode = false; break;
         case 1036: case 1039: t->altSendsEscape = false; break;
         case 1047: switchScreenBufferMode (t, false); break;
         case 1048: esc_DECRC (t); break;
         case 1049: switchScreenBufferMode (t, false); esc_DECRC (t); break;
         case 2004: t->bracketedPasteMode = false; break;
         default:
            break;
         }
      }
      setState (t, State_Normal);
}

static void setFgFromPalIx (Terminal *t)
{
      if (t->fgPalIx < 0)
         t->attrs.fg = t->rgb_fg;
      else if (t->opts.boldColors && (t->attrs.flags & CELL_BOLD) && t->fgPalIx >= 0 && t->fgPalIx <= 7)
         t->attrs.fg = t->palette256 [t->fgPalIx + 8];
      else
         t->attrs.fg = t->palette256 [t->fgPalIx];
}

static void setBgFromPalIx (Terminal *t)
{
      if (t->bgPalIx < 0)
         t->attrs.bg = t->rgb_bg;
      else
         t->attrs.bg = t->palette256 [t->bgPalIx];
}

static void csi_SGR (Terminal *t)
{
      for (size_t k = 0; k < t->nInputOps; ++k)
      {
         uint32_t attr = t->inputOps [k];

         switch (attr)
         {
         case 0:
            t->attrs.uc_pt = ' ';
            t->attrs.flags = CELL_DEFAULT_BG;
            t->rgb_fg = t->opts.fg;
            t->rgb_bg = t->opts.bg;
            t->fgPalIx = t->defaultFgPalIx;
            setFgFromPalIx (t);
            t->bgPalIx = t->defaultBgPalIx;
            setBgFromPalIx (t);
            break;
         case 1: t->attrs.flags  |= CELL_BOLD; setFgFromPalIx (t); break;
         case 2: t->attrs.flags &= ~CELL_BOLD; setFgFromPalIx (t); break;
         case 3: t->attrs.flags  |= CELL_ITALIC; break;
         case 4: t->attrs.flags  |= CELL_UNDERLINE; break;
         case 5: /* blink on */ break;
         case 7: t->attrs.flags  |= CELL_INVERSE; break;
         case 8: t->attrs.flags  |= CELL_CONCEAL; break;
         case 9: t->attrs.flags  |= CELL_STRIKE; break;
         case 10: t->attrs.flags &= ~CELL_BOLD; t->attrs.flags &= ~CELL_ITALIC; setFgFromPalIx (t); break;
         case 11: t->attrs.flags  |= CELL_BOLD; t->attrs.flags &= ~CELL_ITALIC; setFgFromPalIx (t); break;
         case 12: t->attrs.flags &= ~CELL_BOLD; t->attrs.flags  |= CELL_ITALIC; setFgFromPalIx (t); break;
         case 13: t->attrs.flags  |= CELL_BOLD; t->attrs.flags  |= CELL_ITALIC; setFgFromPalIx (t); break;
         case 14: case 15: case 16: case 17: case 18: case 19:
            t->attrs.flags &= ~CELL_BOLD; t->attrs.flags &= ~CELL_ITALIC; setFgFromPalIx (t);
            break;
         case 22: t->attrs.flags &= ~CELL_BOLD; setFgFromPalIx (t); break;
         case 23: t->attrs.flags &= ~CELL_ITALIC; break;
         case 24: t->attrs.flags &= ~CELL_UNDERLINE; break;
         case 25: /* blink off */ break;
         case 27: t->attrs.flags &= ~CELL_INVERSE; break;
         case 28: t->attrs.flags &= ~CELL_CONCEAL; break;
         case 29: t->attrs.flags &= ~CELL_STRIKE; break;

         // standard foregrounds (bright if bold)
         case 30: case 31: case 32: case 33: case 34: case 35: case 36: case 37:
            t->fgPalIx = attr - 30;
            setFgFromPalIx (t);
            break;

         case 38:
            if (k >= t->nInputOps - 1) break;
            switch (t->inputOps [++k])
            {
            case 5:
               if (k >= t->nInputOps - 1) break;
               if (t->inputOps [++k] < 256)
               {
                  t->fgPalIx = t->inputOps [k];
                  setFgFromPalIx (t);
               }
               break;
            case 2:
               if (t->nInputOps - k < 4) { k = t->nInputOps; break; }
               t->rgb_fg = rgb(t->inputOps[k+1], t->inputOps[k+2], t->inputOps[k+3]);
               k += 3;
               t->fgPalIx = -1;
               setFgFromPalIx (t);
               break;
            default:
               break;
            }
            break;
         case 39:
            t->rgb_fg = t->opts.fg;
            t->fgPalIx = t->defaultFgPalIx;
            setFgFromPalIx (t);
            break;

         // standard backgrounds
         case 40: case 41: case 42: case 43: case 44: case 45: case 46: case 47:
            t->attrs.flags &= ~CELL_DEFAULT_BG;
            t->bgPalIx = attr - 40;
            setBgFromPalIx (t);
            break;

         case 48:
            if (k >= t->nInputOps - 1) break;
            switch (t->inputOps [++k])
            {
            case 5:
               if (k >= t->nInputOps - 1) break;
               if (t->inputOps [++k] < 256)
               {
                  t->attrs.flags &= ~CELL_DEFAULT_BG;
                  t->bgPalIx = t->inputOps [k];
                  setBgFromPalIx (t);
               }
               break;
            case 2:
               if (t->nInputOps - k < 4) { k = t->nInputOps; break; }
               t->rgb_bg = rgb(t->inputOps[k+1], t->inputOps[k+2], t->inputOps[k+3]);
               k += 3;
               t->attrs.flags &= ~CELL_DEFAULT_BG;
               t->bgPalIx = -1;
               setBgFromPalIx (t);
               break;
            default:
               break;
            }
            break;
         case 49:
            t->attrs.flags |= CELL_DEFAULT_BG;
            t->rgb_bg = t->opts.bg;
            t->bgPalIx = t->defaultBgPalIx;
            setBgFromPalIx (t);
            break;

         // bright colored foregrounds
         case 90: case 91: case 92: case 93: case 94: case 95: case 96: case 97:
            t->fgPalIx = attr - 82;
            setFgFromPalIx (t);
            break;

         // bright colored backgrounds
         case 100: case 101: case 102: case 103: case 104: case 105: case 106:
         case 107:
            t->attrs.flags &= ~CELL_DEFAULT_BG;
            t->bgPalIx = attr - 92;
            setBgFromPalIx (t);
            break;

         default:
            break;
         }
      }
      setState (t, State_Normal);
}

static void csi_priDA (Terminal *t)
{
      reply (t, "\x1b[?" DEVICE_ID "c");
      setState (t, State_Normal);
}

static void csi_secDA (Terminal *t)
{
      reply (t, "\x1b[>41;0;0c"); // VT420
      setState (t, State_Normal);
}

static void esc_RIS (Terminal *t)
{
      resetTerminal (t);
      setState (t, State_Normal);
}

static void csi_DECSTR (Terminal *t)
{
      resetScreen (t);
      resetAttrs (t);
      setState (t, State_Normal);
}

static void csiq_DECSCL (Terminal *t)
{
      if (t->nInputOps > 0)
      {
         switch (t->inputOps [0])
         {
         case 61: t->compatLevel = Compat_VT100; break;
         case 62: t->compatLevel = Compat_VT400; break;
         case 63: t->compatLevel = Compat_VT400; break;
         case 64: t->compatLevel = Compat_VT400; break;
         case 65: t->compatLevel = Compat_VT400; break;
         default:
            break;
         }
      }
      setState (t, State_Normal);
}

static void csi_XTWINOPS (Terminal *t)
{
      // ignore
      setState (t, State_Normal);
}

static void csi_XTMODKEYS (Terminal *t)
{
    if (!t->nInputOps) t->modifyOtherKeys=t->opts.modifyOtherKeys;
    else if (t->nInputOps<=2 && t->inputOps[0]==4) {
        unsigned value=t->nInputOps==2?t->inputOps[1]:0;
        if (value<=2) t->modifyOtherKeys=value;
    }
    setState(t,State_Normal);
}

void terminal_feed (Terminal *t, const unsigned char *input, size_t inputSize)
{
      hideCursor (t);
      screen_pageToBottom (t->cf);
      for (size_t readPos = 0; readPos < inputSize && !t->failed; ++readPos)
      {
         unsigned char ch = input [readPos];

         if (ch < '\x20')
         {

            switch (ch)
            {
            case '\x1b':
               t->inputOps [0] = 0;
               t->nInputOps = 1;
               t->inputOpsFull = false;

               switch (t->inputState)
               {
               case State_OSC: t->stringState = String_OSC; break;
               case State_DCS: t->stringState = String_DCS; break;
               default: t->stringState = String_Null; break;
               }
               setState (t, t->compatLevel == Compat_VT52
                         ? State_Escape_VT52
                         : State_Escape);
               break;
            case '\a':
               switch (t->inputState)
               {
               case State_OSC: handle_OSC (t); break;
               default: if (t->onBell) t->onBell(t->userdata); break;
               }
               break;
            case '\b': csi_CUB_arg (t, 1); break;
            case '\t': inp_HT (t); break;
            case '\r': inp_CR (t); break;
            case '\f': case '\v': case '\n': esc_IND_keepState (t); break;
            case '\x0e': t->charsetState.gl = 1; break;
            case '\x0f': t->charsetState.gl = 0; break;
            case '\x18': case '\x1a': // CAN and SUB interrupts any sequence
               setState (t, State_Normal);
               break;
            case '\x00': case '\x01': case '\x02': case '\x03': case '\x04':
            case '\x05': case '\x06': case '\x10': case '\x11': case '\x12':
            case '\x13': case '\x14': case '\x15': case '\x16': case '\x17':
            case '\x19': case '\x1c': case '\x1d': case '\x1e': case '\x1f':
               break; // ignore C0 control codes w/o special meaning
            default:
               break;
            }
            continue;
         }

         switch (t->inputState)
         {
         case State_Normal:
            inputGraphicChar (t, ch);
            break;
         case State_IgnoreSequence:

            if (ch >= '\x40' && ch <= '\x7e') // DEC-STD-070: final chars
               setState (t, State_Normal);
            break;
         case State_Escape_VT52:
            switch (ch)
            {
            case '=':
               t->keypadMode = Keypad_Application;
               setState (t, State_Normal);
               break;
            case '>':
               t->keypadMode = Keypad_Normal;
               setState (t, State_Normal);
               break;
            case '<':
               t->compatLevel = Compat_VT100;
               setState (t, State_Normal);
               break;
            case 'A': csi_CUU (t); break;
            case 'B': csi_CUD (t); break;
            case 'C': csi_CUF (t); break;
            case 'D': csi_CUB (t); break;
            case 'F':
               t->charsetState = (CharsetState){.gr=2};
               t->charsetState.g [t->charsetState.gl] = Charset_DecSpec;
               setState (t, State_Normal);
               break;
            case 'G':
               t->charsetState = (CharsetState){.gr=2};
               setState (t, State_Normal);
               break;
            case 'H': csi_CUP (t); break;
            case 'I': esc_RI (t); break;
            case 'J': csi_ED (t); break;
            case 'K': csi_EL (t); break;
            case 'Y': setState (t, State_VT52_CUP_Arg1); break;
            case 'Z': reply (t, "\x1b/Z"); setState (t, State_Normal); break;
            case 'c': esc_RIS (t); break; // allow "reset" command to escape VT52
            default: unhandledInput (t, ch); break;
            }
            break;
         case State_VT52_CUP_Arg1:
            t->inputOps [0] = input [readPos] - 31;
            setState (t, State_VT52_CUP_Arg2);
            break;
         case State_VT52_CUP_Arg2:
            t->inputOps [1] = input [readPos] - 31;
            t->nInputOps = 2;
            csi_CUP (t);
            break;
         case State_Escape:
            switch (ch)
            {
            case ' ': setState (t, State_Esc_SPC); break;
            case '!': case '"': case '&': case '\'':
               setState (t, State_Esc_Ignore);
               break;
            case '#': setState (t, State_Esc_Hash); break;
            case '%': setState (t, State_Esc_Pct); break;
            case '[': t->csiStart = true; setState (t, State_CSI); break;
            case ']': t->argLen = 0; t->argOverflow = false; setState (t, State_OSC); break;
            case '(': case ')': case '*': case '+':
            case '-': case '.': case '/':
            case ',': case '$': // from ISO/IEC 2022 (absorbed, treat as no-op)
               t->scsDst = ch;
               t->scsMod = '\0';
               setState (t, State_SelectCharset);
               break;
            case 'D': esc_IND (t); break;
            case 'M': esc_RI (t); break;
            case 'E': esc_NEL (t); break;
            case 'H': esc_HTS (t); break;
            case 'N': t->charsetState.ss = 2; setState (t, State_Normal); break;
            case 'O': t->charsetState.ss = 3; setState (t, State_Normal); break;
            case 'P': t->argLen = 0; t->argOverflow = false; setState (t, State_DCS); break;
            case 'c': esc_RIS (t); break;
            case '6': esc_BI (t); break;
            case '7': esc_DECSC (t); break;
            case '8': esc_DECRC (t); break;
            case '9': esc_FI (t); break;
            case '=':
               t->keypadMode = Keypad_Application;
               setState (t, State_Normal);
               break;
            case '>':
               t->keypadMode = Keypad_Normal;
               setState (t, State_Normal);
               break;
            case '<':
               t->compatLevel = Compat_VT400;
               setState (t, State_Normal);
               break;
            case '~': t->charsetState.gr = 1; setState (t, State_Normal); break;
            case 'n': t->charsetState.gl = 2; setState (t, State_Normal); break;
            case '}': t->charsetState.gr = 2; setState (t, State_Normal); break;
            case 'o': t->charsetState.gl = 3; setState (t, State_Normal); break;
            case '|': t->charsetState.gr = 3; setState (t, State_Normal); break;
            case '\\': // ST - string terminator
               switch (t->stringState)
               {
               case String_DCS: handle_DCS (t); break;
               case String_OSC: handle_OSC (t); break;
               case String_Null:
                  setState (t, State_Normal); // cancel string state
                  break;
               }
               break;
            default: unhandledInput (t, ch); break;
            }
            break;
         case State_Esc_Ignore:
            unhandledInput (t, ch);
            break;
         case State_Esc_SPC:
            switch (ch)
            {
            case 'F':

               setState (t, State_Normal);
               break;
            case 'G':

               setState (t, State_Normal);
               break;
            case 'L':

               setState (t, State_Normal);
               break;
            case 'M':

               setState (t, State_Normal);
               break;
            case 'N':

               setState (t, State_Normal);
               break;
            default: unhandledInput (t, ch); break;
            }
            break;
         case State_Esc_Hash:
            switch (ch)
            {
            case '3':

               setState (t, State_Normal);
               break;
            case '4':

               setState (t, State_Normal);
               break;
            case '5':

               setState (t, State_Normal);
               break;
            case '6':

               setState (t, State_Normal);
               break;
            case '8': esch_DECALN (t); break;
            default: unhandledInput (t, ch); break;
            }
            break;
         case State_Esc_Pct:
            switch (ch)
            {
            case '@':

               t->charsetState = (CharsetState){.gr=2};
               t->charsetState.g [t->charsetState.gr] = Charset_IsoLatin1;
               setState (t, State_Normal);
               break;
            case 'G':

               t->charsetState = (CharsetState){.gr=2};
               setState (t, State_Normal);
               break;
            default: unhandledInput (t, ch); break;
            }
            break;
         case State_SelectCharset:
            if (ch < 0x30) // intermediate
               t->scsMod = ch;
            else
               esc_DCS (t, ch);
            break;
         case State_CSI:
            switch (ch)
            {
            COLLECT_NUMERIC_PARAMS;
            case 'A': csi_CUU (t); break;
            case 'B': csi_CUD (t); break;
            case 'C': csi_CUF (t); break;
            case 'D': csi_CUB (t); break;
            case 'E': csi_CNL (t); break;
            case 'F': csi_CPL (t); break;
            case 'G': csi_CHA (t); break;
            case 'H': case 'f': csi_CUP (t); break;
            case 'I': csi_CHT (t); break;
            case 'J': csi_ED (t); break;
            case 'K': csi_EL (t); break;
            case 'L': csi_IL (t); break;
            case 'M': csi_DL (t); break;
            case 'P': csi_DCH (t); break;
            case 'S': csi_SU (t); break;
            case 'T': csi_SD (t); break;
            case 'X': csi_ECH (t); break;
            case 'Z': csi_CBT (t); break;
            case '@': csi_ICH (t); break;
            case '`': csi_HPA (t); break;
            case 'a': csi_HPR (t); break;
            case 'b': csi_REP (t); break;
            case 'c': csi_priDA (t); break;
            case 'd': csi_VPA (t); break;
            case 'e': csi_VPR (t); break;
            case 'g': csi_TBC (t); break;
            case 'h': csi_SM (t); break;
            case 'l': csi_RM (t); break;
            case 'm': csi_SGR (t); break;
            case 'n': csi_DSR (t); break;
            case 'r': csi_STBM (t); break;
            case 's': csi_SCOSC_SLRM (t); break;
            case 't': csi_XTWINOPS (t); break;
            case 'u': csi_SCORC (t); break;
            case '\'': setState (t, State_CSI_Quote); break;
            case '\"': setState (t, State_CSI_DblQuote); break;
            case '!': setState (t, State_CSI_Bang); break;
            case '?': setState (t, t->csiStart
                                ? State_CSI_priv
                                : State_IgnoreSequence);
               break;
            case ' ': setState (t, State_CSI_SPC); break;
            case '>': setState (t, t->csiStart
                                ? State_CSI_GT
                                : State_IgnoreSequence);
               break;
            default: unhandledInput (t, ch); break;
            }
            t->csiStart = false;
            break;
         case State_CSI_Bang:
            switch (ch)
            {
            case 'p': csi_DECSTR (t); break;
            default: unhandledInput (t, ch); break;
            }
            break;
         case State_CSI_Quote:
            switch (ch)
            {
            case '}': csi_DECIC (t); break;
            case '~': csi_DECDC (t); break;
            default: unhandledInput (t, ch); break;
            }
            break;
         case State_CSI_DblQuote:
            switch (ch)
            {
            case 'p': csiq_DECSCL (t); break;
            default: unhandledInput (t, ch); break;
            }
            break;
         case State_CSI_SPC:
            switch (ch)
            {
            case '@': csi_ecma48_SL (t); break;
            case 'A': csi_ecma48_SR (t); break;
            case 'q': csi_DECSCUSR (t); break;
            default: unhandledInput (t, ch); break;
            }
            break;
         case State_CSI_GT:
            switch (ch)
            {
            COLLECT_NUMERIC_PARAMS;
            case 'c': csi_secDA (t); break;
            case 'm': csi_XTMODKEYS (t); break;
            default: unhandledInput (t, ch); break;
            }
            break;
         case State_CSI_priv:
            switch (ch)
            {
            COLLECT_NUMERIC_PARAMS;
            case 'h': csi_privSM (t); break;
            case 'l': csi_privRM (t); break;
            case 'm': csi_XTQMODKEYS (t); break;
            default: unhandledInput (t, ch); break;
            }
            break;
         case State_DCS:
            if (t->argLen < sizeof t->argBuf - 1) t->argBuf[t->argLen++] = ch;
            else t->argOverflow = true;
            break;
         case State_OSC:
            if (t->argLen < sizeof t->argBuf - 1) t->argBuf[t->argLen++] = ch;
            else t->argOverflow = true;
            break;
         }
      }

      showCursor (t);
}

static Point selectPoint (Terminal *t, int pX, int pY)
{
      pX = min (max (0, pX) - min(max(0,pX),t->opts.border), max(0,t->winPx - 2 * t->opts.border));
      pY = min (max (0, pY) - min(max(0,pY),t->opts.border), max(0,t->winPy - 2 * t->opts.border));
      return (Point){min (pX / t->glyphPx, t->nCols), min (pY / t->glyphPy, t->nRows - 1)};
}

void terminal_selectStart (Terminal *t, int pX, int pY, bool cycleSnapTo)
{
      if (cycleSnapTo)
      {
         terminal_selectExtend (t, pX, pY, true);
         return;
      }

      Point pt = selectPoint (t, pX, pY);

      Rect *selection = &t->cf->selection;
      t->cf->snapTo = SNAP_CHAR;
      selection->tl = pt;
      selection->br = pt;
      t->selectUpdatesTop = false;
      t->selectUpdatesLeft = false;

      hideCursor (t);
      screen_expose (t->cf);
}

void terminal_selectExtend (Terminal *t, int pX, int pY, bool cycleSnapTo)
{
      if (rect_null (t->cf->selection))
      {
         // nothing to extend; start a new selection instead
         terminal_selectStart (t, pX, pY, false);
         return;
      }

      Point pt = selectPoint (t, pX, pY);

      Rect *selection = &t->cf->selection;
      if (cycleSnapTo)
         t->cf->snapTo = (t->cf->snapTo + 1) % 3;

      if (selection->rectangular)
      {
         t->selectUpdatesLeft = pt.x < rect_mid (*selection).x;
         t->selectUpdatesTop = pt.y < rect_mid (*selection).y;
      }
      else
         t->selectUpdatesLeft = t->selectUpdatesTop = point_lt (pt, rect_mid (*selection));

      if (t->selectUpdatesTop && t->selectUpdatesLeft)
         selection->tl = pt;
      else if (t->selectUpdatesTop)
      {
         selection->br.x = pt.x;
         selection->tl.y = pt.y;
      }
      else if (t->selectUpdatesLeft)
      {
         selection->tl.x = pt.x;
         selection->br.y = pt.y;
      }
      else
         selection->br = pt;

      hideCursor (t);
      screen_expose (t->cf);
}

void terminal_selectUpdate (Terminal *t, int pX, int pY)
{
      Point pt = selectPoint (t, pX, pY);

      Rect *selection = &t->cf->selection;
      if (rect_null(*selection)) return;

      if (selection->rectangular)
      {
         if (t->selectUpdatesLeft && pt.x > selection->br.x)
         {
            { int tmp = selection->tl.x; selection->tl.x = selection->br.x; selection->br.x = tmp; }
            t->selectUpdatesLeft = false;
         }
         else if (!t->selectUpdatesLeft && pt.x < selection->tl.x)
         {
            { int tmp = selection->tl.x; selection->tl.x = selection->br.x; selection->br.x = tmp; }
            t->selectUpdatesLeft = true;
         }

         if (t->selectUpdatesTop && pt.y > selection->br.y)
         {
            { int tmp = selection->tl.y; selection->tl.y = selection->br.y; selection->br.y = tmp; }
            t->selectUpdatesTop = false;
         }
         else if (!t->selectUpdatesTop && pt.y < selection->tl.y)
         {
            { int tmp = selection->tl.y; selection->tl.y = selection->br.y; selection->br.y = tmp; }
            t->selectUpdatesTop = true;
         }

         if (t->selectUpdatesTop && t->selectUpdatesLeft)
            selection->tl = pt;
         else if (t->selectUpdatesTop)
         {
            selection->br.x = pt.x;
            selection->tl.y = pt.y;
         }
         else if (t->selectUpdatesLeft)
         {
            selection->tl.x = pt.x;
            selection->br.y = pt.y;
         }
         else
            selection->br = pt;
      }
      else if (t->selectUpdatesTop)
      {
         if (point_lt (selection->br, pt))
         {
            selection->tl = selection->br;
            selection->br = pt;
            t->selectUpdatesTop = t->selectUpdatesLeft = false;
         }
         else
         {
            selection->tl = pt;
         }
      }
      else
      {
         if (point_lt (pt, selection->tl))
         {
            selection->br = selection->tl;
            selection->tl = pt;
            t->selectUpdatesTop = t->selectUpdatesLeft = true;
         }
         else
         {
            selection->br = pt;
         }
      }
      screen_expose (t->cf);
}

void terminal_selectClear (Terminal *t)
{
      rect_clear (&t->cf->selection);
      screen_expose (t->cf);
}

void terminal_selectRectangularModeToggle (Terminal *t)
{
      t->cf->selection.rectangular = !t->cf->selection.rectangular;
      screen_expose (t->cf);
}

static void setState(Terminal *t, InputState state)
{
    if (state==State_Normal) {
        t->nInputOps=0;
        t->inputOps[0]=0;
    }
    t->inputState=state;
}

static void resetAttrs(Terminal *t)
{
    t->attrs=t->cf->blank;
    t->inputOps[0]=0;
    t->nInputOps=1;
    csi_SGR(t);
}
static void resetTerminal(Terminal *t)
{
    switchScreenBufferMode(t,false);
    if (t->failed) return;
    t->utf8dec=(Utf8Decoder){0};
    resetScreen(t);
    resetAttrs(t);
    memset(t->tabStops,0,sizeof t->tabStops);
    for (int i=1;i<250;++i) t->tabStops[8*i]=true;
    switchColMode(t,Col_C80);
    screen_dropScrollbackHistory(t->cf);
    if (!screen_resetMargins(t->cf,&t->marginTop,&t->marginBottom)) t->failed=true;
    clearScreen(t);
    t->altScrollMode=t->opts.altScrollMode;
    t->altSendsEscape=t->opts.altSendsEscape;
    t->modifyOtherKeys=t->opts.modifyOtherKeys;
    t->stringState=String_Null;
    setState(t,State_Normal);
    if (t->onOsc) t->onOsc(t->userdata,0,t->opts.title);
}
/* Resizing a hidden primary screen is deferred until the application
 * returns. Keep the saved shell cursor and its row together. */
static bool resize_primary(Screen *s,int cols,int rows,int *cursor)
{
    int oldRows=s->nRows;
    int y=min(*cursor,oldRows-1);
    if (rows<=y) {
        int top,bottom;
        if (!screen_resetMargins(s,&top,&bottom)) return false;
        screen_scrollUp(s,y+1-rows);
        y=rows-1;
    }
    if (!screen_resize(s,cols,rows)) return false;
    if (rows>oldRows) {
        int scroll=min(rows-oldRows,s->historyRows);
        screen_scrollDown(s,scroll);
        y+=scroll;
    }
    *cursor=y;
    return true;
}

static void switchScreenBufferMode(Terminal *t,bool alt)
{
    if (t->altScreenBufferMode==alt) return;
    if (alt) {
        if (!screen_init(&t->frame_alt,t->nCols,t->nRows,0,t->frame_pri.blank)) {
            t->failed=true;
            return;
        }
        screen_setCursorPos(t->cf,t->posY,t->posX);
        t->cf=&t->frame_alt;
        t->cf->cursor.color=t->opts.cr;
        t->savedCursor_DEC=&t->savedCursor_DEC_alt;
    } else {
        int *cursor=t->savedCursor_DEC_pri.isSet ? &t->savedCursor_DEC_pri.posY :
                    &t->frame_pri.cursor.posY;
        if (!resize_primary(&t->frame_pri,t->nCols,t->nRows,cursor)) {
            t->failed=true;
            return;
        }
        t->cf=&t->frame_pri;
        screen_free(&t->frame_alt);
        t->savedCursor_DEC_alt.isSet=false;
        t->savedCursor_DEC=&t->savedCursor_DEC_pri;
        rect_clear(&t->cf->selection);
    }
    t->altScreenBufferMode=alt;
    screen_getMargins(t->cf,&t->marginTop,&t->marginBottom);
    screen_expose(t->cf);
}

static void placeGraphicChar(Terminal *t)
{
    uint32_t pt=t->utf8dec.unicode;
    int w=wcwidth((wchar_t)pt);
    if (!w) return;
    if (pt>0xffff) pt=0;
    if (w<0) {w=1; pt=0xfffd;}
    if (w==2 && t->autoWrapMode && !t->lastCol && t->posX==rightEdge(t)-1)
        t->lastCol=true;
    if (t->autoWrapMode && t->lastCol) {
        screen_getCell(t->cf,t->posY,t->posX)->flags|=CELL_WRAP;
        inp_CR(t);
        inp_LF(t);
    }
    if (t->insertMode) {
        t->nInputOps=1;
        t->inputOps[0]=w;
        csi_ICH(t);
    }
    Cell c=t->attrs;
    c.uc_pt=pt;
    int right=rightEdge(t);
    bool wide=w==2 && t->posX<right-1;
    screen_put(t->cf,t->posY,t->posX,c,wide);
    if (wide) ++t->posX;
    if (t->posX==right-1) t->lastCol=true;
    else ++t->posX;
}
static void utf8_end(Terminal *t)
{
    if (t->utf8dec.remaining) {
        t->utf8dec.remaining=0;
        t->utf8dec.valid=false;
        t->utf8dec.unicode=0xfffd;
        placeGraphicChar(t);
    }
}
static void utf8_unicode(Terminal *t,uint32_t cp)
{
    if (!cp) return;
    t->utf8dec.unicode=cp;
    t->utf8dec.valid=true;
    placeGraphicChar(t);
}
static void utf8_push(Terminal *t,unsigned char ch)
{
    Utf8Decoder *d=&t->utf8dec;
    if ((ch>>6)==2) {
        if (d->remaining) {
            if (d->remaining==2 && d->unicode==0 && ch<0xa0) d->valid=false;
            d->unicode=(d->unicode<<6)|(ch&63);
            --d->remaining;
        } else d->valid=false;
        if (!d->remaining) {
            if (!d->valid) d->unicode=0xfffd;
            placeGraphicChar(t);
        }
        return;
    }
    if ((ch>>5)==6) {
        utf8_end(t); d->unicode=ch&31; d->remaining=1; d->valid=d->unicode>1;
    } else if ((ch>>4)==14) {
        utf8_end(t); d->unicode=ch&15; d->remaining=2; d->valid=true;
    } else if ((ch>>3)==30) {
        utf8_end(t); d->unicode=ch&7; d->remaining=3; d->valid=true;
    } else if ((ch>>2)==62) {
        utf8_end(t); d->unicode=ch&3; d->remaining=4; d->valid=false;
    } else if ((ch>>1)==126) {
        utf8_end(t); d->unicode=ch&1; d->remaining=5; d->valid=false;
    } else {
        d->unicode=0xfffd; d->remaining=0; d->valid=false;
        placeGraphicChar(t);
    }
}
static void inputGraphicChar(Terminal *t,unsigned char ch)
{
    CharsetState *s=&t->charsetState;
    if (!(ch&128)) {
        utf8_end(t);
        Charset cs=s->g[s->ss?s->ss:s->gl];
        s->ss=0;
        if (cs==Charset_UTF8) utf8_unicode(t,ch<127?ch:0);
        else if (ch>=32 && (cs==Charset_IsoLatin1 || ch<127))
            utf8_unicode(t,charCodes[cs][ch-32]);
    } else {
        Charset cs=s->g[s->gr];
        if (cs==Charset_UTF8) utf8_push(t,ch);
        else if (ch>=160 && (cs==Charset_IsoLatin1 || ch<255))
            utf8_unicode(t,charCodes[cs][ch-160]);
    }
}
static void jumpToPrevTabStop(Terminal *t)
{
    while (t->posX>0 && !t->tabStops[--t->posX]) {}
    t->lastCol=false;
}
static void jumpToNextTabStop(Terminal *t)
{
    int last=rightEdge(t)-1;
    while (t->posX<last && !t->tabStops[++t->posX]) {}
    t->lastCol=false;
}
static void esc_HTS(Terminal *t)
{
    t->tabStops[t->posX]=true;
    setState(t,State_Normal);
}
static void csi_TBC(Terminal *t)
{
    if (t->inputOps[0]==0) t->tabStops[t->posX]=false;
    else if (t->inputOps[0]==3) memset(t->tabStops,0,sizeof t->tabStops);
    setState(t,State_Normal);
}

static void reply(Terminal *t,const char *text)
{
    if (!terminal_write(t,text,strlen(text),false) && errno!=EIO) t->failed=true;
}
static void formatted_reply(Terminal *t,const char *format,unsigned a,unsigned b)
{
    char buf[64];
    int n=snprintf(buf,sizeof buf,format,a,b);
    if (n>=0 && (size_t)n<sizeof buf) terminal_write(t,buf,(size_t)n,false);
}
static void csi_DSR(Terminal *t)
{
    if (t->inputOps[0]==5) reply(t,"\x1b[0n");
    else if (t->inputOps[0]==6)
        formatted_reply(t,"\x1b[%u;%uR",t->posY+1-(t->originMode==Origin_Absolute?0:t->marginTop),t->posX+1);
    setState(t,State_Normal);
}
static void esch_DECALN(Terminal *t)
{
    Cell attrs=t->attrs;
    int fi=t->fgPalIx,bi=t->bgPalIx;
    uint32_t fg=t->rgb_fg,bg=t->rgb_bg;
    resetAttrs(t);
    fillScreen(t,'E');
    t->attrs=attrs; t->fgPalIx=fi; t->bgPalIx=bi; t->rgb_fg=fg; t->rgb_bg=bg;
    setState(t,State_Normal);
}
static void handle_DCS(Terminal *t)
{
    t->argBuf[t->argLen]=0;
    if (!t->argOverflow && !strncmp(t->argBuf,"$q",2)) {
        if (!strcmp(t->argBuf,"$q\"p")) {
            if (t->compatLevel==Compat_VT400) reply(t,"\x1bP1$r64;1\"p\x1b\\");
        } else reply(t,"\x1bP0$r\x1b\\");
    }
    setState(t,State_Normal);
}
static void color_reply(Terminal *t,int cmd,int index,uint32_t color)
{
    char buf[64];
    unsigned r=((color>>16)&255)*257, g=((color>>8)&255)*257, b=(color&255)*257;
    int n;
    if (index>=0) n=snprintf(buf,sizeof buf,"\x1b]%d;%d;rgb:%04x/%04x/%04x\x1b\\",cmd,index,r,g,b);
    else n=snprintf(buf,sizeof buf,"\x1b]%d;rgb:%04x/%04x/%04x\x1b\\",cmd,r,g,b);
    if (n>=0 && (size_t)n<sizeof buf) terminal_write(t,buf,(size_t)n,false);
}
static void handle_OSC(Terminal *t)
{
    t->argBuf[t->argLen]=0;
    char *end;
    long cmd=strtol(t->argBuf,&end,10);
    if (!t->argOverflow && t->argBuf[0]>='0' && t->argBuf[0]<='9' &&
        (*end==';' || !*end) && cmd>=0 && cmd<=120) {
        const char *arg=*end ? end+1 : end;
        switch (cmd) {
        case 4: {
            long index=strtol(arg,&end,10);
            if (end!=arg && index>=0 && index<256 && !strcmp(end,";?"))
                color_reply(t,cmd,index,t->palette256[index]);
            break;
        }
        case 10: case 17: case 11: case 19: case 12:
            if (!strcmp(arg,"?")) {
                uint32_t color=cmd==12?t->cf->cursor.color:
                    (cmd==10||cmd==17?t->attrs.fg:t->attrs.bg);
                color_reply(t,cmd,-1,color);
            }
            break;
        default:
            if (t->onOsc) t->onOsc(t->userdata,cmd,arg);
            break;
        }
    }
    setState(t,State_Normal);
}
static void csi_XTQMODKEYS(Terminal *t)
{
    if (t->nInputOps<=1) {
        unsigned arg=t->nInputOps?t->inputOps[0]:1;
        if (arg<=2) formatted_reply(t,"\x1b[>%um",arg,0);
        else if (arg==4) formatted_reply(t,"\x1b[>4;%um",t->modifyOtherKeys,0);
    }
    setState(t,State_Normal);
}

TerminalOptions terminal_defaults(void)
{
    return (TerminalOptions){.fg=0xffffff,.cr=0xffffff,.opacity=255,.saveLines=500,.title="fullterm",
        .boldColors=true,.altSendsEscape=true,.modifyOtherKeys=1,
        .palette16={0,0xcd0000,0x00cd00,0xcdcd00,0x0000ee,0xcd00cd,0x00cdcd,0xe5e5e5,
            0x7f7f7f,0xff0000,0x00ff00,0xffff00,0x5c5cff,0xff00ff,0x00ffff,0xffffff}};
}
bool terminal_init(Terminal *t,int gx,int gy,int wx,int wy,int fd,TerminalOptions opts)
{
    if (gx<1||gy<1||wx<1||wy<1||opts.border<0||opts.border>INT_MAX/2) return false;
    *t=(Terminal){.glyphPx=gx,.glyphPy=gy,.winPx=wx,.winPy=wy,.ptyFd=fd,.opts=opts,.firstRead=true};
    t->nCols=max(1,(wx-2*opts.border)/gx);
    t->nRows=max(1,(wy-2*opts.border)/gy);
    Cell blank={.fg=opts.fg,.bg=opts.bg,.uc_pt=' ',.flags=CELL_DEFAULT_BG};
    if (!screen_init(&t->frame_pri,t->nCols,t->nRows,opts.saveLines,blank)) return false;
    t->cf=&t->frame_pri;
    t->cf->cursor.color=opts.cr;
    t->savedCursor_DEC=&t->savedCursor_DEC_pri;
    t->marginBottom=t->nRows;
    if (fd>=0) {
        int flags=fcntl(fd,F_GETFL);
        if (flags<0||fcntl(fd,F_SETFL,flags|O_NONBLOCK)<0) {terminal_free(t);return false;}
    }
    memcpy(t->palette256,opts.palette16,sizeof opts.palette16);
    for (unsigned r=0;r<6;++r)
        for (unsigned g=0;g<6;++g)
            for (unsigned b=0;b<6;++b)
                t->palette256[16+36*r+6*g+b]=rgb(r?55+40*r:0,g?55+40*g:0,b?55+40*b:0);
    for (unsigned s=0;s<24;++s) t->palette256[232+s]=rgb(8+10*s,8+10*s,8+10*s);
    t->defaultFgPalIx=opts.fg==t->palette256[15]?15:-1;
    t->defaultBgPalIx=opts.bg==t->palette256[0]?0:-1;
    resetTerminal(t);
    if (t->failed) {terminal_free(t);return false;}
    return true;
}
void terminal_free(Terminal *t)
{
    screen_free(&t->frame_pri);
    screen_free(&t->frame_alt);
    free(t->writeBuf);
    *t=(Terminal){0};
}

bool terminal_resize(Terminal *t,int wx,int wy)
{
    if (wx<1||wy<1) return false;
    int cols=max(1,(wx-2*t->opts.border)/t->glyphPx);
    int rows=max(1,(wy-2*t->opts.border)/t->glyphPy);
    if (cols>UINT16_MAX||rows>UINT16_MAX) return false;
    if (cols!=t->nCols||rows!=t->nRows) {
        screen_pageToBottom(t->cf);
        bool ok=t->altScreenBufferMode ? screen_resize(t->cf,cols,rows) :
                resize_primary(t->cf,cols,rows,&t->posY);
        if (!ok) {t->failed=true;return false;}
        screen_getMargins(t->cf,&t->marginTop,&t->marginBottom);
        t->nCols=cols;t->nRows=rows;
        t->nColsEff=t->horizMarginMode?min(t->nColsEff,cols):cols;
        t->hMargin=t->horizMarginMode?max(0,min(t->hMargin,t->nColsEff-2)):0;
        normalizeCursorPos(t);
        showCursor(t);
        screen_expose(t->cf);
    }
    t->winPx=wx;t->winPy=wy;
    return pty_resize(t->ptyFd,cols,rows);
}
bool terminal_hasPendingWrite(const Terminal *t) {return t->writePos<t->writeLen;}
bool terminal_write(Terminal *t,const void *bytes,size_t len,bool userInput)
{
    const unsigned char *data=bytes;
    if (!len||(userInput&&t->keyboardLocked)) return true;
    if (userInput&&t->localEcho) {
        for (size_t i=0;i<len;++i) {
            unsigned char c=data[i];
            if (c=='\r'||c>=' ') terminal_feed(t,&c,1);
            else {
                unsigned char echo[2]={'^',c+64};
                terminal_feed(t,echo,2);
            }
        }
    }
    if (!userInput && (len>1024*1024 || t->writeReplies>1024*1024-len)) return true;
    if (!terminal_hasPendingWrite(t)) {
        ssize_t n=t->ptyFd<0?0:write(t->ptyFd,data,len);
        if (n<0 && errno!=EAGAIN && errno!=EINTR) return false;
        if (n>0) {data+=n;len-=n;}
    }
    if (!len) return true;
    if (t->writePos) {
        t->writeLen-=t->writePos;
        memmove(t->writeBuf,t->writeBuf+t->writePos,t->writeLen);
        t->writePos=0;
    }
    if (len>SIZE_MAX-t->writeLen) {t->failed=true;return false;}
    size_t need=t->writeLen+len;
    if (need>t->writeCap) {
        size_t cap=t->writeCap>SIZE_MAX/2?need:t->writeCap*2;
        if (cap<need) cap=need;
        unsigned char *buf=realloc(t->writeBuf,cap);
        if (!buf) {t->failed=true;return false;}
        t->writeBuf=buf;t->writeCap=cap;
    }
    memcpy(t->writeBuf+t->writeLen,data,len);
    t->writeLen=need;
    if (!userInput) t->writeReplies+=len;
    return true;
}
bool terminal_flushPty(Terminal *t)
{
    if (!terminal_hasPendingWrite(t)) return true;
    ssize_t n=write(t->ptyFd,t->writeBuf+t->writePos,t->writeLen-t->writePos);
    if (n<0) return errno==EAGAIN||errno==EINTR;
    t->writePos+=n;
    /* Replies and input share the FIFO. Bound outstanding replies by
     * the bytes still queued, even if the queue never fully drains. */
    size_t pending=t->writeLen-t->writePos;
    if (t->writeReplies>pending) t->writeReplies=pending;
    if (t->writePos==t->writeLen) t->writePos=t->writeLen=t->writeReplies=0;
    return true;
}
bool terminal_readPty(Terminal *t)
{
    ssize_t n=read(t->ptyFd,t->inputBuf,sizeof t->inputBuf);
    if (n<0) return errno==EAGAIN||errno==EINTR;
    if (!n) return false;
    if (t->firstRead) {
        t->firstRead=false;
        pty_resize(t->ptyFd,t->nCols,t->nRows);
    }
    terminal_feed(t,t->inputBuf,(size_t)n);
    return !t->failed;
}
void terminal_setHasFocus(Terminal *t,bool focus)
{
    if (t->hasFocus != focus && t->mouseTrk.focusEventMode)
        terminal_write(t, focus ? "\x1b[I" : "\x1b[O", 3, false);
    t->hasFocus = focus;
    showCursor(t);
}

void terminal_mouse(Terminal *t, int x, int y, int button, bool release, bool motion, VtModifier mod)
{
    MouseTrackingMode mode = t->mouseTrk.mode;
    if (mode == Mouse_Disabled || (mode == Mouse_X10_Compat && (release || motion)) ||
        (motion && (mode < Mouse_VT200_ButtonEvent || (button == 3 && mode != Mouse_VT200_AnyEvent)))) return;
    x = min(t->nCols, max(0, x - t->opts.border) / t->glyphPx + 1);
    y = min(t->nRows, max(0, y - t->opts.border) / t->glyphPy + 1);
    if (motion) {
        if (x == t->mouseX && y == t->mouseY) return;
        t->mouseX = x;
        t->mouseY = y;
    }
    if (release && button > 2) return;
    int cb = release && t->mouseTrk.enc != Enc_SGR ? 3 : button;
    if (motion) cb += 32;
    if (mode != Mouse_X10_Compat) {
        if (mod & Mod_shift) cb += 4;
        if (mod & Mod_alt) cb += 8;
        if (mod & Mod_control) cb += 16;
    }
    unsigned char buf[64] = "\x1b[M";
    size_t len = 3;
    if (t->mouseTrk.enc == Enc_SGR)
        len = (size_t)snprintf((char *)buf, sizeof buf, "\x1b[<%d;%d;%d%c", cb, x, y, release ? 'm' : 'M');
    else if (t->mouseTrk.enc == Enc_URXVT)
        len = (size_t)snprintf((char *)buf, sizeof buf, "\x1b[%d;%d;%dM", cb + 32, x, y);
    else if (t->mouseTrk.enc == Enc_UTF8) {
        len += utf8_encode(cb + 32, buf + len);
        len += utf8_encode(min(x, 2015) + 32, buf + len);
        len += utf8_encode(min(y, 2015) + 32, buf + len);
    } else {
        buf[len++] = (unsigned char)(cb + 32);
        buf[len++] = (unsigned char)(min(x, 223) + 32);
        buf[len++] = (unsigned char)(min(y, 223) + 32);
    }
    if (len < sizeof buf) terminal_write(t, buf, len, false);
}
char *terminal_selectFinish(Terminal *t, size_t *len)
{
    showCursor(t);
    return screen_selectedUtf8(t->cf,len);
}

bool terminal_key(Terminal *t,VtKey key,VtModifier mod,bool userInput,bool numLock)
{
    /* Ordered predicate tables preserve the upstream key precedence. */
    bool application=t->keypadMode==Keypad_Application && !numLock;
    bool vt52=t->compatLevel==Compat_VT52;
    struct {bool enabled; const InputSpec *specs;} tables[]={
        {t->autoNewlineMode,is_ReturnKey_ANL},
        {(mod&Mod_alt)&&!t->bkspSendsDel,is_Alt_BackspaceKey_BkSp},
        {t->modifyOtherKeys==2 && mod,is_modOtherKeys2},
        {t->modifyOtherKeys>0 && mod,is_modOtherKeys},
        {t->modifyOtherKeys>0 && (mod&Mod_control),is_Control_modOtherKeys},
        {t->altSendsEscape && (mod&Mod_control_alt)==Mod_control_alt,is_ControlAlt_altSendsEscape},
        {t->altSendsEscape && (mod&Mod_alt),is_Alt_altSendsEscape},
        {mod&Mod_alt,is_Alt},
        {mod&Mod_control,is_Control},
        {mod&Mod_shift,is_Shift},
        {!t->bkspSendsDel,is_BackspaceKey_BkSp},
        {vt52&&application,is_VT52_KeypadKeys},
        {vt52,is_VT52_CursorKeys},
        {vt52,is_VT52_FunctionKeys},
        {mod&&application,is_Mod_Appl_KeypadKeys},
        {application,is_Appl_KeypadKeys},
        {mod,is_Mod_CursorKeys},
        {t->cursorKeyMode==Cursor_Application,is_Appl_CursorKeys},
        {mod,is_Mod_Ansi},
        {mod,is_Mod_Ansi_FunctionKeys},
        {true,is_Ansi},
        {true,is_Ansi_CursorKeys},
        {true,is_Ansi_FunctionKeys},
        {true,is_Ansi_KeypadKeys}
    };
    for (size_t i=0;i<sizeof tables/sizeof *tables;++i) {
        if (!tables[i].enabled) continue;
        for (const InputSpec *s=tables[i].specs;s->key!=Key_NONE;++s) {
            if (s->key!=key) continue;
            size_t len=s->length?s->length:strlen(s->input);
            unsigned char buf[32];
            if (len>sizeof buf) return false;
            for (size_t j=0;j<len;++j)
                buf[j]=mod && (unsigned char)s->input[j]==255?'0'+getModifierCode(mod):s->input[j];
            return terminal_write(t,buf,len,userInput);
        }
    }
    return true;
}
bool terminal_byte(Terminal *t,uint8_t ch,VtModifier mod,bool userInput)
{
    const char *exempt="!#$%&*()-+=?.,:;<>'\"";
    bool encode=ch && strchr(exempt,ch)?(mod&Mod_control_alt)!=0:mod!=0;
    if ((t->modifyOtherKeys==2 && encode) ||
        (t->modifyOtherKeys==1 && (mod&Mod_control) && ch>' ')) {
        if (ch<' ' && (mod&Mod_control)) {
            const char *map=mod&Mod_shift?"@ABCDEFGHIJKLMNOPQRSTUVWXYZ{|}^/":" abcdefghijklmnopqrstuvwxyz[\\]^/";
            ch=map[ch];
        }
        char buf[16];
        int n=snprintf(buf,sizeof buf,"\x1b[27;%u;%u~",(unsigned)getModifierCode(mod),(unsigned)ch);
        return n>=0 && (size_t)n<sizeof buf && terminal_write(t,buf,n,userInput);
    }
    if (mod&Mod_alt) {
        if (t->altSendsEscape) {
            unsigned char buf[2]={27,ch};
            return terminal_write(t,buf,2,userInput);
        }
        unsigned char buf[4];
        size_t n=utf8_encode(ch|128,buf);
        return terminal_write(t,buf,n,userInput);
    }
    return terminal_write(t,&ch,1,userInput);
}
void terminal_pasteSelection(Terminal *t,const char *text)
{
    size_t len=strlen(text);
    if (len>SIZE_MAX-12) {t->failed=true;return;}
    char *buf=malloc(len+12);
    if (!buf) {t->failed=true;return;}
    size_t n=0;
    if (t->bracketedPasteMode) {memcpy(buf,"\x1b[200~",6);n=6;}
    for (size_t i=0;i<len;++i) {
        if (t->bracketedPasteMode && text[i]==27) continue;
        buf[n++]=text[i]=='\n'?'\r':text[i];
    }
    if (t->bracketedPasteMode) {memcpy(buf+n,"\x1b[201~",6);n+=6;}
    if (!terminal_write(t,buf,n,true)) t->failed=true;
    free(buf);
}
