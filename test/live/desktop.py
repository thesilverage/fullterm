#!/usr/bin/env python3
# Copyright (C) 2026 The Silver Age.
# SPDX-License-Identifier: GPL-3.0-or-later
"""Desktop input and clipboard tests in a private native Mango display."""
import os
import subprocess
import sys
import tempfile
from pathlib import Path
import time

sys.dont_write_bytecode = True
from common import wait_for

binary, keyboard, out = map(lambda p: Path(p).resolve(), sys.argv[1:4])
out.mkdir(parents=True, exist_ok=True)
font = Path(os.environ["REFERENCE_FONT_PATH"]) / "IBMPlexMono-Regular.ttf"
wide = Path(os.environ["REFERENCE_FONT_PATH"]) / "NotoSansJP[wght].ttf"
env = dict(os.environ, WLR_BACKENDS="headless", WLR_HEADLESS_OUTPUTS="1",
           WLR_XWAYLAND="/nonexistent", LC_CTYPE="C.UTF-8")
for key in ("DISPLAY", "WAYLAND_DISPLAY", "MANGO_INSTANCE_SIGNATURE",
            "DBUS_SESSION_BUS_ADDRESS", "__EGL_VENDOR_LIBRARY_FILENAMES"):
    env.pop(key, None)
config = out / "mango.conf"
config.write_text("animations = 0\nborder_px = 0\ngap_outer_horizontal = 0\ngap_outer_vertical = 0\n")
with tempfile.TemporaryDirectory(prefix="fullterm-desktop-") as runtime:
    env["XDG_RUNTIME_DIR"] = runtime
    env["XDG_CONFIG_HOME"] = runtime
    with (out / "mango.log").open("w") as log:
        compositor = subprocess.Popen(["mango", "-d", "-c", str(config)],
                                      stderr=log, stdout=log, env=env)
    clients = []
    try:
        socket = wait_for(lambda: next(Path(runtime).glob("wayland-*"), None), "Wayland socket")
        env["WAYLAND_DISPLAY"] = socket.name.removesuffix(".lock")
        def launch(name, command, *options):
            with (out / f"{name}.log").open("w") as log:
                proc = subprocess.Popen([str(binary), "--font", str(font),
                    "--wide-font", str(wide), "--title", name, *options, "-e", *command],
                    env=dict(env, WAYLAND_DEBUG="1"), stdout=log, stderr=log)
            clients.append(proc)
            time.sleep(.5)
            (out / "client.maps").write_text(Path(f"/proc/{proc.pid}/maps").read_text())
            assert proc.poll() is None
            return proc

        def keys(*args):
            subprocess.run([str(keyboard), *args], env=env, check=True, timeout=10)

        def test_input():
            dest = Path(runtime) / "typed"
            client = launch("input", ["sh", "-c", f"stty -echo; head -n 1 > {dest}"])
            keys("--compose", "--repeat", "\n")
            assert client.wait(timeout=10) == 0
            data = dest.read_bytes()
            assert data.startswith("é".encode()) and data[2:-1] == b"a" * (len(data)-3)
            assert len(data) > 5, data

        def test_paste(primary):
            dest = Path(runtime) / ("primary" if primary else "clipboard")
            text = ("界" + "a" * 1024 + "\n") * 256
            copy = ["wl-copy", "--type", "text/plain;charset=utf-8"]
            if primary:
                copy.append("--primary")
            subprocess.run(copy, input=text.encode(), env=env, check=True, timeout=10)
            client = launch(dest.name, ["sh", "-c",
                f"stty raw -echo; sleep 1; head -c {len(text.encode())} > {dest}"])
            keys("--primary" if primary else "--paste")
            assert client.wait(timeout=15) == 0
            assert dest.read_bytes() == text.replace("\n", "\r").encode()

        def pointer(*args):
            subprocess.run([str(keyboard.with_name("live-pointer")), *args],
                           env=env, check=True, timeout=10)

        def test_mouse_report():
            dest = Path(runtime) / "mouse"
            client = launch("mouse", ["sh", "-c",
                f"stty raw -echo; printf '\\033[?1002;1006h'; head -c 48 > {dest}"])
            pointer("drag", "20", "40", "50", "60")
            pointer("wheel", "20", "40", "20", "40")
            assert client.wait(timeout=5) == 0
            assert dest.read_bytes() == b"\x1b[<0;3;2M\x1b[<32;6;3M\x1b[<0;6;3m\x1b[<65;3;2M\x1b[<67;3;2M"

        def test_two_windows():
            dimensions = Path(runtime) / "dimensions"
            source_code = (
                "import os,time; "
                "s=os.get_terminal_size(); "
                f"open({str(dimensions)!r},'w').write(str(s.columns)+' '+str(s.lines)); "
                "print(('x'*(s.columns-1)+'\\n')*(s.lines-1)+'x'*(s.columns-1),end='',flush=True); "
                "time.sleep(60)")
            source = launch("source", [sys.executable, "-c", source_code], "--font-size", "4")
            cols, rows = map(int, wait_for(lambda: dimensions.read_text() if dimensions.exists() else None,
                                           "source grid").split())
            pointer("drag", "6", "6", "1274", "714")
            keys("--copy")
            expected = (("x" * (cols-1) + "\n") * (rows-1) + "x" * (cols-1)).encode()
            # Compare the actual exported data, then paste it into a slow
            # reader in a second fullterm while the original owner stays alive.
            with subprocess.Popen(["wl-paste", "--no-newline"], env=env, stdout=subprocess.PIPE) as slow:
                assert slow.stdout.read(1) == b"x"
                time.sleep(.4)
                slow.terminate()
                slow.wait(timeout=5)
            data = subprocess.check_output(["wl-paste", "--no-newline"], env=env, timeout=10)
            assert len(data) > 8192 and data.strip(b"x\n") == b"", (len(data), len(expected))
            assert data.count(b"x") >= len(expected) * .9, (len(data), len(expected))
            dest = Path(runtime) / "two-window"
            reader = launch("reader", ["sh", "-c", f"stty raw -echo; sleep 2; head -c {len(data)} > {dest}"])
            keys("--paste")
            assert reader.wait(timeout=15) == 0
            assert dest.read_bytes() == data.replace(b"\n", b"\r")
            source.terminate()
            source.wait(timeout=5)

        def test_input_method():
            dest = Path(runtime) / "ime"
            with subprocess.Popen([str(keyboard.with_name("live-ime"))], env=env, stdout=subprocess.PIPE) as ime:
                assert ime.stdout.readline() == b"ready\n"
                client = launch("ime", ["sh", "-c", f"stty raw -echo; head -c 3 > {dest}; sleep 1"])
                try:
                    # Establish the seat's keyboard capability. The IME
                    # sends its commit when the terminal enables text input.
                    if client.poll() is None:
                        keys("--idle")
                    assert ime.wait(timeout=5) == 0
                    assert client.wait(timeout=5) == 0
                    assert dest.read_bytes() == "界".encode()
                finally:
                    if ime.poll() is None:
                        ime.terminate()
                        ime.wait(timeout=5)

        def test_osc52():
            client = launch("osc52", ["sh", "-c",
                "stty raw -echo; head -c 1 >/dev/null; "
                "printf '\\033]52;c;aGVsbG8=\\007\\033]52;c;?\\007"
                "\\033]52oops;c;WA==\\007\\033]52;c;WA=\\007'; sleep 5"])
            keys("x")
            data = subprocess.check_output(["wl-paste", "--no-newline"], env=env, timeout=10)
            assert data == b"hello", data
            client.terminate()
            client.wait(timeout=5)

        def test_editor():
            dest = Path(runtime) / "edited"
            client = launch("nano", ["nano", "--ignorercfiles", str(dest)])
            keys("hello ", "--compose", "--ctrl-o", "\n", "--ctrl-x")
            assert client.wait(timeout=10) == 0
            assert dest.read_text() == "hello é\n"

        def test_multiplexer():
            dest = Path(runtime) / "multiplexed"
            client = launch("tmux", ["tmux", "-S", str(Path(runtime) / "tmux.sock"), "-f", "/dev/null",
                                      "new-session", "sh"])
            keys("printf 'multiplexer' > " + str(dest) + "\n")
            wait_for(lambda: dest.exists() and dest.stat().st_size, "tmux shell output")
            assert dest.read_text() == "multiplexer"
            keys("exit\n")
            assert client.wait(timeout=10) == 0

        test_input()
        test_input_method()
        test_paste(False)
        test_paste(True)
        test_mouse_report()
        test_two_windows()
        test_osc52()
        test_editor()
        test_multiplexer()
        print("Compose, repeat, IME, clipboard/primary paste, two-window transfer, OSC 52, editor and multiplexer passed")
    finally:
        for client in clients:
            if client.poll() is None:
                client.terminate()
                client.wait(timeout=5)
        compositor.terminate()
        compositor.wait(timeout=10)
