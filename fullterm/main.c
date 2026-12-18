/* Copyright (C) 2026 The Silver Age.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#define _POSIX_C_SOURCE 200809L
#include "settings.h"
#include <locale.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef FULLTERM_VERSION
#define FULLTERM_VERSION "0.1"
#endif

static void usage(FILE *out)
{
    fprintf(out, "Usage: fullterm --font FILE [options] [-e COMMAND ARG...]\n"
                 "Options: --wide-font FILE --bold-font FILE --italic-font FILE --bold-italic-font FILE\n"
                 "         --font-size N --geometry COLSxROWS --size WIDTHxHEIGHT --scrollback N\n"
                 "         --fg RRGGBB --bg RRGGBB --cursor-color RRGGBB --color0..15 RRGGBB\n"
                 "         --shell FILE --title TITLE --opacity 0..1\n"
                 "         --border N --autoCopy true|false --showWraps true|false\n"
                 "         --altScroll true|false --altSendsEscape true|false --boldColors true|false\n"
                 "         --modifyOtherKeys 0..2\n");
}

static bool number(const char *s, int *out, int min, int max)
{
    char *end;
    long n = strtol(s, &end, 10);
    if (end == s || *end || n < min || n > max) return false;
    *out = (int)n;
    return true;
}

static bool color(const char *s, uint32_t *out)
{
    if (*s == '#') ++s;
    if (strlen(s) != 6 || strspn(s, "0123456789abcdefABCDEF") != 6) return false;
    *out = (uint32_t)strtoul(s, NULL, 16);
    return true;
}

static bool dimensions(const char *s, int *w, int *h)
{
    char *end;
    long x = strtol(s, &end, 10);
    if (*end != 'x' || x < 1 || x > 65535) return false;
    int y;
    if (!number(end + 1, &y, 1, 65535)) return false;
    *w = (int)x;
    *h = y;
    return true;
}

static bool setting(Settings *s, const char *key, const char *value)
{
#define STRING(name, field) if (!strcmp(key, name)) { s->field = value; return true; }
    STRING("font", font)
    STRING("wide-font", wide_font)
    STRING("dwfont", wide_font)
    STRING("bold-font", bold)
    STRING("italic-font", italic)
    STRING("bold-italic-font", bold_italic)
    STRING("shell", shell)
    STRING("title", terminal.title)
    STRING("T", terminal.title)
#undef STRING
    if (!strcmp(key, "font-size") || !strcmp(key, "fontsize")) return number(value, &s->pixels, 1, 256);
    if (!strcmp(key, "scrollback") || !strcmp(key, "saveLines")) return number(value, &s->terminal.saveLines, 0, 50000);
    if (!strcmp(key, "border")) return number(value, &s->terminal.border, 0, 3000);
    if (!strcmp(key, "geometry")) return dimensions(value, &s->cols, &s->rows);
    if (!strcmp(key, "size")) {
        s->cols = s->rows = 0;
        return dimensions(value, &s->width, &s->height);
    }
    if (!strcmp(key, "fg")) return color(value, &s->terminal.fg);
    if (!strcmp(key, "bg")) return color(value, &s->terminal.bg);
    if (!strcmp(key, "cursor-color") || !strcmp(key, "cr")) return color(value, &s->terminal.cr);
    int index;
    if (!strncmp(key, "color", 5) && number(key + 5, &index, 0, 15))
        return color(value, &s->terminal.palette16[index]);
    if (!strcmp(key, "modifyOtherKeys")) {
        int n;
        if (!number(value, &n, 0, 2)) return false;
        s->terminal.modifyOtherKeys = (uint8_t)n;
        return true;
    }
    struct {const char *name; bool *value;} flags[] = {
        {"autoCopy", &s->auto_copy}, {"showWraps", &s->show_wraps},
        {"altScroll", &s->terminal.altScrollMode}, {"altSendsEscape", &s->terminal.altSendsEscape},
        {"boldColors", &s->terminal.boldColors}
    };
    for (size_t i = 0; i < sizeof flags / sizeof *flags; ++i) {
        if (strcmp(key, flags[i].name)) continue;
        if (!strcmp(value, "true")) *flags[i].value = true;
        else if (!strcmp(value, "false")) *flags[i].value = false;
        else return false;
        return true;
    }
    if (!strcmp(key, "opacity")) {
        char *end;
        double n = strtod(value, &end);
        if (end == value || *end || !(n >= 0 && n <= 1)) return false;
        s->terminal.opacity = (uint8_t)(n * 255 + 0.5);
        return true;
    }
    return false;
}

int main(int argc, char **argv)
{
    setlocale(LC_CTYPE, "");
    Settings s = {.width = 641, .height = 373,
                  .pixels = 16, .terminal = terminal_defaults()};
    s.terminal.border = 2;
    for (int i = 1; i < argc; ++i) {
        const char *key = argv[i];
        if (!strcmp(key, "--help") || !strcmp(key, "-help")) { usage(stdout); return 0; }
        if (!strcmp(key, "--version") || !strcmp(key, "-version")) { puts("fullterm " FULLTERM_VERSION); return 0; }
        if (!strcmp(key, "-e") && i + 1 < argc) { s.command = argv + i + 1; break; }
        if (key[0] == '-' && i + 1 < argc) {
            key += key[1] == '-' ? 2 : 1;
            if (setting(&s, key, argv[++i])) continue;
        }
        usage(stderr);
        return 1;
    }
    if (!s.font || !*s.font) {
        fprintf(stderr, "fullterm: --font FILE is required\n");
        return 1;
    }
    if (setenv("FULLTERM_VERSION", FULLTERM_VERSION, 1) < 0) {
        perror("fullterm: setenv FULLTERM_VERSION");
        return 1;
    }
    return window_run(&s);
}
