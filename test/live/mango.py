#!/usr/bin/env python3
# Copyright (C) 2026 The Silver Age.
# SPDX-License-Identifier: GPL-3.0-or-later
"""Run a real interactive shell in a private native Mango session."""
import argparse
import json
import os
from pathlib import Path
import shlex
import shutil
import subprocess
import sys
import tempfile
import time

sys.dont_write_bytecode = True
from common import wait_for


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binary", type=Path)
    parser.add_argument("keyboard", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    out = args.output.resolve()
    out.mkdir(parents=True, exist_ok=True)
    font = Path(os.environ["REFERENCE_FONT_PATH"]) / "IBMPlexMono-Regular.ttf"
    config = out / "mango.conf"
    settings = """animations = 0
border_px = 0
blur = 0
shadows = 0
gap_outer_horizontal = 0
gap_outer_vertical = 0
auto_reload_config = 0
root_color = 0x0000ffff
"""
    config.write_text(settings)
    shell = out / "shell.sh"
    shell.write_text(f"#!/bin/sh\nexport PS1='> ' PS2='> '\nexec {shlex.quote(shutil.which('bash'))} --noprofile --norc -i\n")
    shell.chmod(0o755)
    env = dict(os.environ, WLR_BACKENDS="headless", WLR_HEADLESS_OUTPUTS="1",
               WLR_XWAYLAND="/nonexistent", SHELL=str(shell))
    for key in ("DISPLAY", "WAYLAND_DISPLAY", "MANGO_INSTANCE_SIGNATURE", "DBUS_SESSION_BUS_ADDRESS", "__EGL_VENDOR_LIBRARY_FILENAMES"):
        env.pop(key, None)
    with tempfile.TemporaryDirectory(prefix="fullterm-live-") as runtime:
        env["XDG_RUNTIME_DIR"] = runtime
        env["XDG_CONFIG_HOME"] = runtime
        config_dir = Path(runtime) / "fullterm"
        config_dir.mkdir()
        # Old settings must be ignored even when the file is invalid.
        (config_dir / "config").write_text("invalid configuration\n")
        env["FULLTERM_FONT"] = "/nonexistent/legacy-font.ttf"
        binary = str(args.binary.resolve())
        missing = subprocess.run([binary], env=env, capture_output=True, text=True, timeout=5)
        assert missing.returncode == 1 and "--font FILE is required" in missing.stderr
        assert subprocess.run([binary, "--help"], env=env, capture_output=True, timeout=5).returncode == 0
        with (out / "mango.log").open("w") as log:
            compositor = subprocess.Popen(["mango", "-d", "-c", str(config)], env=env, stdout=log, stderr=log)
            client = None
            try:
                socket = wait_for(lambda: next(Path(runtime).glob("wayland-*"), None), "Wayland socket")
                ipc = wait_for(lambda: next(Path(runtime).glob("mango-*.sock"), None), "Mango IPC socket")
                env.update(WAYLAND_DISPLAY=socket.name.removesuffix(".lock"), MANGO_INSTANCE_SIGNATURE=str(ipc))
                command_dir = Path(runtime)
                with (out / "client.log").open("w") as trace:
                    client = subprocess.Popen([binary, "--font", "/nonexistent/wrapper-font.ttf",
                                               "--size", "100x80", "--title", "wrapper",
                                               "--font", str(font), "--size", "641x373",
                                               "--title", "configured"],
                                              env=dict(env, WAYLAND_DEBUG="1"), stdout=trace, stderr=trace)

                def clients():
                    result = subprocess.check_output(["mmsg", "get", "all-clients"], env=env)
                    return json.loads(result)["clients"]

                def info(predicate):
                    return next((c for c in clients() if predicate(c)), None)

                def dispatch(command):
                    result = subprocess.check_output(["mmsg", "dispatch", command], env=env)
                    assert json.loads(result)["success"], command

                def type_keys(*keys):
                    subprocess.run([str(args.keyboard.resolve()), *keys], env=env, check=True, timeout=10)

                def shell_file(command, name):
                    path = command_dir / name
                    type_keys(f"{command} > {path}\n")
                    wait_for(lambda: path.exists() and path.stat().st_size, name)
                    return path.read_text().strip()

                def capture(name, window, scale=1):
                    path = out / f"{name}.png"
                    geometry = f'{window["x"]},{window["y"]} {window["width"]}x{window["height"]}'
                    subprocess.run(["grim", "-s", str(scale), "-g", geometry, str(path)], env=env, check=True)
                    return path

                def compare(a, b):
                    return subprocess.run(["compare", "-metric", "AE", str(a), str(b), "null:"], capture_output=True).returncode == 0

                window = wait_for(lambda: info(lambda c: c["width"] == 1280), "tiled terminal")
                assert window["appid"] == "fullterm" and not window["is_xwayland"]
                assert window["title"] == "configured"
                assert shell_file("echo $TERM:$COLORTERM", "environment") == "xterm-256color:truecolor"
                version = subprocess.check_output([str(args.binary.resolve()), "--version"],
                                                  env=env, text=True).strip().removeprefix("fullterm ")
                assert shell_file("echo $FULLTERM_VERSION", "version") == version
                tiled = shell_file("stty size", "tiled")
                (out / "client.maps").write_text(Path(f"/proc/{client.pid}/maps").read_text())
                type_keys("seq 1 150\n")
                time.sleep(0.5)
                bottom = capture("bottom", window)
                type_keys("--page-up")
                time.sleep(0.3)
                assert not compare(bottom, capture("history", window)), "scrollback did not change the image"
                type_keys("--page-down")
                time.sleep(0.3)
                assert compare(bottom, capture("bottom-again", window)), "scrollback did not restore pixels"
                dispatch("togglefloating")
                window = wait_for(lambda: info(lambda c: c["width"] == 641 and c["height"] == 373), "floating terminal")
                floating = shell_file("stty size", "floating")
                assert floating != tiled
                # Resize while a child continuously writes and verify Ctrl-C is serviced.
                type_keys("yes fullterm\n")
                for _ in range(4):
                    dispatch("smartresizewin,left")
                window = wait_for(lambda: info(lambda c: c["width"] < 641), "narrowed terminal")
                type_keys("--interrupt")
                assert shell_file("echo responsive", "responsive") == "responsive"
                assert shell_file("stty size", "narrowed") != floating
                dispatch("togglefloating")
                wait_for(lambda: info(lambda c: c["width"] == 1280), "retiled terminal")
                config.write_text(settings + "monitor_rule=name:HEADLESS-1,scale:2\n")
                dispatch("reload_config")
                window = wait_for(lambda: info(lambda c: c["width"] == 640), "scale two terminal")
                assert shell_file("stty size", "scale-two") != tiled
                capture("scale-two", window, 2)
                # Three controlled frames after resize. Silent reads leave the
                # terminal untouched until each disjoint row update is sent.
                type_keys(r"printf '\033[?25l\033[2J\033[H\033[41m \033[0m'; read -rs x; "
                          r"printf '\033[3;1H\033[42m \033[0m'; read -rs x; "
                          r"printf '\033[1;1H\033[44m \033[0m'; read -rs x; "
                          r"printf '\033[?25h'" + "\n")

                def colors(name, expected):
                    def matches():
                        image = capture(name, window, 2)
                        result = subprocess.check_output(["magick", str(image), "-depth", "8",
                                                          "-unique-colors", "txt:-"], text=True)
                        actual = {line.split("#")[1].split()[0][:6] for line in result.splitlines()[1:]}
                        return actual == expected
                    wait_for(matches, f"exact color set of {name}")

                colors("rotation-a", {"000000", "CD0000"})
                type_keys("\n")
                colors("rotation-b", {"000000", "CD0000", "00CD00"})
                type_keys("\n")
                colors("rotation-a-again", {"000000", "0000EE", "00CD00"})
                type_keys("\n")
                type_keys("exit\n")
                assert client.wait(timeout=10) == 0
                trace_text = (out / "client.log").read_text()
                for event in (".ack_configure(", ".release()", ".set_buffer_scale(2)", ".frame(", ".key("):
                    assert event in trace_text, f"missing {event}"
                assert "Xwayland startup failed" in (out / "mango.log").read_text()
                # Immediate child exit must wake the loop without user input.
                subprocess.run([str(args.binary.resolve()), "--font", str(font)],
                               env=dict(env, SHELL=shutil.which("true")), check=True, timeout=10)
                # A descendant can keep the PTY open beyond the direct child's
                # exit. SIGCHLD must wake poll without waiting for a hangup.
                subprocess.run([str(args.binary.resolve()), "--font", str(font),
                                "-e", "sh", "-c", "trap '' HUP; sleep 8 & exit 0"],
                               env=env, check=True, timeout=5)
                with (out / "close.log").open("w") as trace:
                    client = subprocess.Popen([str(args.binary.resolve()), "--font", str(font)],
                                              env=dict(env, WAYLAND_DEBUG="1"), stdout=trace, stderr=trace)
                    wait_for(lambda: info(lambda c: c["appid"] == "fullterm"), "close test terminal")
                    dispatch("smartkillclient")
                    assert client.wait(timeout=10) == 0
                assert ".close()" in (out / "close.log").read_text()
                for opacity, expected in ((0, (0, 0, 255)), (.5, (128, 0, 127)), (1, (255, 0, 0))):
                    client = subprocess.Popen([str(args.binary.resolve()), "--font", str(font),
                                               "--bg", "ff0000", "--opacity", str(opacity),
                                               "-e", "sh", "-c", "printf '\\033[?25l\\033[2J\\033[H\\033[48;2;0;255;0m \\033[0m'; read x"],
                                              env=env)
                    window = wait_for(lambda: info(lambda c: c["appid"] == "fullterm"), "opacity terminal")

                    def sample(x, y):
                        geometry = f'{window["x"]+x},{window["y"]+y} 1x1'
                        return tuple(subprocess.check_output(["grim", "-t", "ppm", "-g", geometry, "-"], env=env)[-3:])

                    def blended():
                        actual = sample(0, 0)
                        return all(abs(a-b) <= 1 for a,b in zip(actual, expected)) and sample(3, 3) == (0, 255, 0)

                    wait_for(blended, f"compositor blending at opacity {opacity}")
                    type_keys("\n")
                    assert client.wait(timeout=10) == 0
                print("Compositor background and explicit cell opacity passed")
                print("Mango shell: typing, scrollback, rapid resize, scale, continuous output, color rotation and child/window exit passed")
            finally:
                if client and client.poll() is None:
                    client.terminate()
                    client.wait(timeout=10)
                compositor.terminate()
                compositor.wait(timeout=10)


if __name__ == "__main__":
    main()
