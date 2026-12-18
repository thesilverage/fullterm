# fullterm usage

Use a native Wayland session and a UTF-8 locale. Launch with a regular
monospace font file and optionally a wide font.

```sh
fullterm --font /path/to/regular.ttf --wide-font /path/to/cjk.ttf
fullterm -font /path/to/regular.ttf -geometry 100x30 -e sh -c 'printf "hello\n"; exec sh'
```

Fullterm has built-in defaults for its options and requires an explicit
font file. It does not search for fonts. Use `fullterm --help` for the
available command-line options. Repeated options take the last value,
and `-e` passes all remaining arguments to the child command.
The former `fullterm/config` file and `FULLTERM_FONT` environment variable
are no longer read.

For persistent settings, create a shell wrapper such as this one.

```sh
#!/bin/sh
exec /usr/local/bin/fullterm \
    --font /path/to/regular.ttf \
    --wide-font /path/to/cjk.ttf \
    --font-size 16 \
    --geometry 100x30 \
    --scrollback 2000 \
    --fg eeeeee --bg 181818 \
    --opacity 0.85 \
    "$@"
```

Adjust the executable and font paths to match your installation. Arguments
passed to the wrapper can override its defaults.

A geometry requests a size in cells. The compositor may override the
requested size according to its layout policy. `size` requests logical
pixels. Output scaling follows the compositor.

## Migration from X resources

Translate X resource values into command-line options. The original
`fontsize`, `dwfont`, `saveLines`, `cr` and
`T` names are accepted as aliases. Font values are explicit file paths,
including style variants. Colors are six hexadecimal digits with an
optional leading `#`. X11 color names and the X resource database are
unavailable. The default title and app ID are fullterm. TERM remains
xterm-256color and COLORTERM remains truecolor.
Child processes inherit FULLTERM_VERSION, which contains the version reported
by `fullterm --version`.

X-specific display, resource-name, GL information and font search path
options are obsolete. Set WAYLAND_DISPLAY to select a Wayland socket.
The compositor owns window placement, decorations and focus. WINDOWID
is not exported by fullterm. The terminal currently has no audible bell
or urgency notification, and login-shell and X diagnostic options are
unavailable.

## Input and selections

- Shift+PageUp and Shift+PageDown scroll the history.
- Drag with the left button to select. Right drag extends a selection.
  Repeated clicks cycle selection granularity. Space during selection
  toggles rectangular selection.
- Ctrl+Shift+C copies the last local selection to the clipboard. Ctrl+Shift+V pastes
  from the clipboard. Middle click or Shift+Insert pastes primary selection.
- Shift bypasses application mouse reporting to select or scroll locally.
- The compositor controls keyboard repeat speed and delay. Compose uses
  xkbcommon and the current locale; configure a compose key in the
  compositor's keyboard layout options.
- Where text-input-v3 is supported, committed input-method text is sent to
  the PTY. Preedit display and surrounding-text editing are currently
  omitted because the terminal does not own the application's edit buffer.
- Without the optional primary-selection protocol, the last local
  selection remains available to middle click and Shift+Insert.
  Standard Wayland clipboard works independently.
- Clipboard writes via OSC 52 require a focused window and a prior input
  serial. OSC 52 queries are disabled. Paste converts line feeds to
  carriage returns and strips escape bytes in bracketed paste mode.

Transfers use the same poll loop as Wayland, the PTY and repeat timers.
The client accepts text up to 64 MiB per incoming selection. It keeps a
snapshot for each outgoing transfer, so replacing the selection during a
transfer does not change its data. Up to 16 pipes are serviced with bounded
nonblocking reads and writes. A disconnected recipient closes its transfer.

Screen output continues during pointer selection. Selection endpoints follow
the terminal's existing history and damage rules. Horizontal wheel events
are reported to applications that enable mouse tracking. Local scrollback
uses vertical wheel events.

The xkbcommon build on the review system reads locale Compose data from a
directory packaged with libX11. Its data files are required for Compose.
Normal installation uses the system's xkbcommon and its Compose data.
Separating the data into its own output is deferred to distribution packaging.
