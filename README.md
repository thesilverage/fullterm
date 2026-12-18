# fullterm

A native Wayland terminal emulator written in C, derived from Zutty by Tom
Szilagyi. It uses CPU rendering, FreeType font rasterization, xkbcommon
keyboard handling and one event loop. It supports translucent backgrounds,
scrollback, truecolor, clipboard and primary selection.

## Build and install

Install a C99 compiler, GNU Make, pkg-config and development headers/libraries
for FreeType, Wayland client and xkbcommon. The generated Wayland protocol
bindings ship with the source. The normal build links against the system's
shared libraries.

```sh
make
make PREFIX="$HOME/.local" install
```

This installs only the binary. Ensure `$HOME/.local/bin` is on your PATH.
Launch from a Wayland session with an explicit monospace font file.

```sh
fullterm --font /absolute/path/to/monospace.ttf
```

All fullterm options are set on the command line. Use a shell wrapper
or alias for personal settings.

Use a UTF-8 locale and the system's xterm-256color terminfo.
See [configuration and usage](doc/FULLTERM.md) for options and migration.

`make PREFIX="$HOME/.local" uninstall` removes the executable.
Run `make clean` to remove the built executable and its objects.
For packaging, set PREFIX and DESTDIR. Build outside the source directory
with BUILD=/absolute/path/to/build. CC, CFLAGS, CPPFLAGS, LDFLAGS, LDLIBS
and PKG_CONFIG are configurable.

Static linking and offline distribution packaging are future distribution
work. The Makefile retains an optional `STATIC=1` link mode for a compatible
toolchain and complete static library dependencies.

## Development

Enter `devenv shell` for a pinned build and headless test environment.
See [test/README.md](test/README.md) for tests and protocol maintenance.

## License

GPL version 3 or (at your option) any later version. See [LICENSE](LICENSE).
Original Zutty code copyright (C) 2020 Tom Szilagyi.
Upstream source: https://git.hq.sig7.se/zutty.git.
