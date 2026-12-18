# Regression tests

Run from the repository root, with the system build dependencies and Python
3, Bash, ImageMagick, xterm-256color terminfo and a UTF-8 locale.
`devenv shell` includes these and sets REFERENCE_FONT_PATH to the directory
containing the IBM Plex Mono and Noto Sans JP test fonts.

```sh
make
make -f test/Makefile all-tests
build/fullterm/core-check
python3 test/reference/run.py build/fullterm/capture --intended
test/reference/parser-errors.sh "$PWD/build/fullterm/capture"
test/render/run.sh /tmp/fullterm-render
build/fullterm/live-check "$REFERENCE_FONT_PATH/IBMPlexMono-Regular.ttf"
test/live/install.sh "$PWD/build/fullterm"
```

The 53 text fixtures and two opaque rendering images came from Zutty 0.19
at commit `3b9ada8`. The intended snapshots correct incomplete RGB sequences
and orphan wide continuation cells. The C capture driver masks the added
default-background flag and uses the upstream title for comparison.
The remaining focused tests exercise resize, terminal parsing, selection,
PTY writes and child exit, malformed input, transparency and buffer reuse.

For native integration, supply Mango, mmsg, grim, wl-copy, wl-paste,
nano and tmux on PATH. The scripts use private headless compositors.
The shell suite also checks the explicit font requirement and repeated
command-line options used by wrappers.

```sh
python3 test/live/mango.py build/fullterm/fullterm build/fullterm/live-type /tmp/fullterm-mango
python3 test/live/desktop.py build/fullterm/fullterm build/fullterm/live-type /tmp/fullterm-desktop
```

The retained performance workload can also be replayed with
`test/live/performance.py` using the same binary and keyboard arguments
and a separate output directory.

For sanitizer testing, build into a fresh absolute BUILD directory with
`CFLAGS="-O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer"`
and `LDFLAGS="-fsanitize=address,undefined -no-pie"`. Use the same flags for
the normal and test Makefiles and point the commands at those binaries.
Set RENDER_CHECK to the alternate render-check binary for render/run.sh.

## Protocol maintenance

The generated C bindings and their XML sources ship with fullterm.
For updates, use wayland-scanner 1.26.0 and explicitly regenerate them.

```sh
fullterm/protocol/generate.sh
sha256sum -c fullterm/protocol/checksums.sha256
```

Review and update the checksums when intentionally changing the protocols.
