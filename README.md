# fullterm

A simple wayland terminal emulator, carried to full term. Forked from Zutty.
Created with the help of my eromenos GPT-6.3 Astra. Astra and I have
had a great time together with such breadth in recent months, but this time
Astra far outpaced me near the finish line. No, Astra flew, and danced,
and sparkled near that finish line. Astra tickled me in a way that I enjoyed.

## Installation

```sh
make
make install
```

Dependencies: C99 compiler, GNU Make, pkg-config, FreeType, Wayland client
and xkbcommon development libraries.

## Usage

Requires an explicit monospace font file.

```sh
fullterm --font /path/to/monospace.ttf
```

All settings are command-line options. Repeated options take the last
value. Single and double hyphen forms are accepted. Shell wrappers
and aliases provide persistent settings.

| Option | Description | Default |
| --- | --- | --- |
| `--font FILE` | Regular font file (required) | |
| `--wide-font FILE`, `--dwfont FILE` | Double-width glyph font | |
| `--bold-font FILE` | Bold font | Regular |
| `--italic-font FILE` | Italic font | Regular |
| `--bold-italic-font FILE` | Bold italic font | Regular |
| `--font-size N`, `--fontsize N` | Font size in pixels | 16 |
| `--geometry COLSxROWS` | Requested size in character cells | |
| `--size WIDTHxHEIGHT` | Requested size in logical pixels | 641×373 |
| `--scrollback N`, `--saveLines N` | History rows | 500 |
| `--border N` | Border width in pixels | 2 |
| `--fg RRGGBB` | Foreground color | ffffff |
| `--bg RRGGBB` | Background color | 000000 |
| `--cursor-color RRGGBB`, `--cr RRGGBB` | Cursor color | ffffff |
| `--color0` through `--color15 RRGGBB` | Individual ANSI palette colors | ANSI palette |
| `--opacity 0..1` | Default background opacity | 1 |
| `--shell FILE` | Shell executable | SHELL or login shell |
| `--title TITLE`, `--T TITLE` | Initial window title | fullterm |
| `--autoCopy true/false` | Automatically copy selections to clipboard | false |
| `--showWraps true/false` | Mark wrapped lines | false |
| `--altScroll true/false` | Alternate-screen scrolling with cursor keys | false |
| `--altSendsEscape true/false` | Prefix Alt-modified input with Escape | true |
| `--boldColors true/false` | Use bright palette colors for bold text | true |
| `--modifyOtherKeys 0..2` | Modified key encoding level | 1 |
| `-e COMMAND [ARG...]` | Execute a command with all remaining arguments | |
| `--help` | Show command-line options | |
| `--version` | Show version | |

Colors accept six hexadecimal digits with an optional leading `#`.
The Wayland app ID is `fullterm`. The socket follows `WAYLAND_DISPLAY`.
Child processes receive `TERM=xterm-256color`, `COLORTERM=truecolor` and
`FULLTERM_VERSION`.

Example shell wrapper:

```sh
#!/bin/sh
exec /usr/local/bin/fullterm \
    --font /path/to/monospace.ttf \
    --font-size 16 --geometry 100x30 \
    --scrollback 2000 --opacity 0.85 "$@"
```

## Keyboard and mouse

| Input | Action |
| --- | --- |
| Shift+PageUp / Shift+PageDown | Scroll history |
| Mouse wheel | Scroll history or report to application |
| Left-button drag | Select text |
| Right-button drag | Extend selection |
| Repeated clicks | Cycle selection granularity |
| Space during selection | Toggle rectangular selection |
| Ctrl+Shift+C | Copy last selection to clipboard |
| Ctrl+Shift+V | Paste clipboard |
| Middle click / Shift+Insert | Paste primary selection |
| Shift+mouse | Bypass application mouse reporting |

Keyboard layout, repeat and Compose follow the compositor and xkbcommon.
Text-input-v3 supports committed input-method text. Primary selection
uses the compositor protocol when available, with a local fallback.
Clipboard writes through OSC 52 require focus and an input serial.
OSC 52 reads are disabled. Incoming selections are limited to 64 MiB.
Paste converts line feeds to carriage returns and strips Escape bytes in
bracketed paste mode. Audible bell, urgency and preedit display are
unsupported.

### Terminal key sequences

Key encoding follows terminal modes set by applications, including VT52,
normal and application cursor keys, and numeric and application keypad
modes. F1–F4 send SS3 P–S in ANSI mode and ESC P–S in VT52 mode.
F5–F20 send CSI followed by 15, 17, 18, 19, 20, 21, 23, 24, 25, 26,
28, 29, 31, 32, 33 and 34 respectively, then `~`.

Insert, Delete, PageUp and PageDown send CSI 2~, 3~, 5~ and 6~.
Cursor Up, Down, Right, Left, Home and End use final letters A, B, C, D,
H and F. ANSI normal mode uses CSI and application mode uses SS3.
VT52 cursor keys use ESC.

In application keypad mode, digits 0–9 use SS3 p–y and the operators
multiply, add, separator, subtract, decimal and divide use SS3 j–o.
Keypad Enter, Tab, Space and Equal use SS3 M, I, space and X.
VT52 application keypad sequences use ESC ? in place of SS3.
NumLock selects numeric input and keyboard layout determines Shift behavior.

ANSI modifier codes are 2 for Shift, 3 for Alt, 4 for Alt+Shift,
5 for Control, 6 for Control+Shift, 7 for Control+Alt and 8 for all three.
Modified cursor and function-key sequences use the modifier as an additional
parameter (for example, Ctrl+Home sends `CSI 1;5H`). Application keypad
sequences retain SS3. Most VT52 sequences omit modifier encoding.

`modifyOtherKeys` controls modified character input. Level 0 uses
traditional encodings, level 1 extends selected combinations, and level 2
encodes a wider range as `CSI 27;modifier;character~`.
For example, Ctrl+C traditionally sends ETX and level 2 sends
`CSI 27;5;99~`. With `altSendsEscape` enabled, Alt+d sends ESC followed
by d in level 0. Terminal shortcuts above take precedence over key encoding.

## License

Copyright (C) 2026 The Silver Age.
Copyright (C) 2020 Tom Szilagyi (original Zutty code).

GPL-3.0-or-later. [LICENSE](LICENSE).
Upstream source: https://git.hq.sig7.se/zutty.git.
