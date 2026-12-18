#!/usr/bin/env python3
# Copyright (C) 2026 The Silver Age.
# SPDX-License-Identifier: GPL-3.0-or-later
"""Measure visible updates and PTY throughput on private Mango outputs."""
import argparse
import gzip
import json
import os
from pathlib import Path
import statistics
import subprocess
import sys
import tempfile
import threading
import time
import tty

sys.dont_write_bytecode = True
from common import wait_for


def marker(color):
    return f"\033[H\033[48;2;{color};19;37m \033[0m".encode()


def child(directory, replays, dictionary):
    tty.setraw(0)
    cols, rows = os.get_terminal_size(0)
    data = gzip.decompress((Path(__file__).resolve().parents[1] / "vtscript.gz").read_bytes())

    def write(data):
        while data:
            count = os.write(1, data)
            data = data[count:]

    write(b"\033[?25l\033[2J" + marker(1))
    (directory / "geometry").write_text(f"{cols}x{rows}")
    for index in range(2, 7):
        assert os.read(0, 1) == b"a"
        (directory / f"key-{index}").write_text(str(time.monotonic_ns()))
        write(marker(index))
    wait_for(lambda: (directory / "frames").exists(), "frame trigger")
    for index in range(10, 70):
        row = bytes([65 + index % 26]) * cols
        frame = b"\033[H" + b"\r\n".join([row] * rows) + marker(index)
        write(frame)
        time.sleep(1 / 60)
    (directory / "frames-done").touch()
    wait_for(lambda: (directory / "replay").exists(), "replay trigger")
    stress_keys = 3 if replays >= 20 else 0

    def read_stress_keys():
        for index in range(stress_keys):
            assert os.read(0, 1) == b"a"
            (directory / f"stress-{index}").write_text(str(time.monotonic_ns()))

    reader = threading.Thread(target=read_stress_keys, daemon=True)
    reader.start()
    write(marker(80))
    started = time.monotonic_ns()
    (directory / "replay-started").write_text(str(started))
    for _ in range(replays):
        write(data)
    ended = time.monotonic_ns()
    write(b"\033c\033[?25l" + marker(81))
    (directory / "replay-done").write_text(f"{len(data)*replays} {started} {ended}")
    reader.join(timeout=5)
    assert not reader.is_alive(), "stress key reader did not complete"
    if dictionary:
        words = Path(dictionary).read_bytes().replace(b"\n", b"\r\n")
        wait_for(lambda: (directory / "dictionary").exists(), "dictionary trigger")
        started = time.monotonic_ns()
        for _ in range(100):
            write(words)
        ended = time.monotonic_ns()
        write(b"\033c\033[?25l" + marker(82))
        (directory / "dictionary-done").write_text(f"{len(words)*100} {started} {ended}")
    wait_for(lambda: (directory / "exit").exists(), "exit trigger")


def cpu_ticks(pid):
    fields = Path(f"/proc/{pid}/stat").read_text().rsplit(")", 1)[1].split()
    return int(fields[11]) + int(fields[12])


def measure(args, width, height):
    out = args.output / f"{width}x{height}"
    out.mkdir(parents=True, exist_ok=True)
    settings = ("animations = 0\nborder_px = 0\nblur = 0\nshadows = 0\n"
                "gap_outer_horizontal = 0\ngap_outer_vertical = 0\n"
                f"monitor_rule=name:HEADLESS-1,width:{width},height:{height},refresh:60,custom:1\n")
    config = out / "mango.conf"
    config.write_text(settings)
    font = Path(os.environ["REFERENCE_FONT_PATH"]) / "IBMPlexMono-Regular.ttf"
    env = dict(os.environ, WLR_BACKENDS="headless", WLR_HEADLESS_OUTPUTS="1",
               WLR_XWAYLAND="/nonexistent")
    for key in ("DISPLAY", "WAYLAND_DISPLAY", "MANGO_INSTANCE_SIGNATURE",
                "DBUS_SESSION_BUS_ADDRESS", "__EGL_VENDOR_LIBRARY_FILENAMES"):
        env.pop(key, None)
    with tempfile.TemporaryDirectory(prefix="fullterm-performance-") as runtime:
        work = Path(runtime)
        env.update(XDG_RUNTIME_DIR=runtime, XDG_CONFIG_HOME=runtime)
        with (out / "mango.log").open("w") as log:
            compositor = subprocess.Popen(["mango", "-d", "-c", str(config)],
                                          env=env, stdout=log, stderr=log)
        client = None
        try:
            socket = wait_for(lambda: next(work.glob("wayland-*"), None), "Wayland socket")
            ipc = wait_for(lambda: next(work.glob("mango-*.sock"), None), "Mango IPC socket")
            env.update(WAYLAND_DISPLAY=socket.name.removesuffix(".lock"), MANGO_INSTANCE_SIGNATURE=str(ipc))
            with (out / "client.log").open("w") as log:
                client = subprocess.Popen([str(args.binary), "--font", str(font), "-e",
                    sys.executable, str(Path(__file__).resolve()), "--child", runtime,
                    str(args.replays), str(args.dictionary) if args.dictionary else ""],
                    env=dict(env, WAYLAND_DEBUG="1"), stdout=log, stderr=log)
            def window():
                clients = json.loads(subprocess.check_output(["mmsg", "get", "all-clients"], env=env))["clients"]
                return next((c for c in clients if c["appid"] == "fullterm" and
                             c["width"] == width and c["height"] == height), None)
            win = wait_for(window, "requested output dimensions")
            wait_for(lambda: (work / "geometry").exists(), "PTY geometry")

            def pixel():
                geometry = f'{win["x"]+3},{win["y"]+3} 1x1'
                ppm = subprocess.check_output(["grim", "-t", "ppm", "-g", geometry, "-"], env=env)
                return tuple(ppm[-3:])

            def visible(color, timeout=30):
                deadline = time.monotonic() + timeout
                while time.monotonic() < deadline:
                    if pixel() == (color, 19, 37):
                        return time.monotonic_ns()
                raise RuntimeError(f"Timed out sampling marker {color}")

            visible(1)
            capture_ms = []
            for _ in range(5):
                started = time.monotonic_ns()
                assert pixel() == (1, 19, 37)
                capture_ms.append((time.monotonic_ns() - started) / 1e6)
            key_to_pty, key_to_visible = [], []
            for index in range(2, 7):
                with subprocess.Popen([str(args.keyboard), "--timestamp", "a"],
                                      env=env, stdout=subprocess.PIPE, text=True) as key:
                    started = int(key.stdout.readline())
                    seen = visible(index)
                    key.wait(timeout=5)
                    assert key.returncode == 0
                received = int((work / f"key-{index}").read_text())
                key_to_pty.append((received - started) / 1e6)
                key_to_visible.append((seen - started) / 1e6)

            trace = out / "client.log"
            trace_start = trace.stat().st_size
            (work / "frames").touch()
            observed = set()
            deadline = time.monotonic() + 30
            while time.monotonic() < deadline:
                r, g, b = pixel()
                if (g, b) == (19, 37) and 10 <= r < 70:
                    observed.add(r)
                    if r == 69:
                        break
            assert 69 in observed, "final fullscreen frame missing"
            wait_for(lambda: (work / "frames-done").exists(), "frame completion")
            with trace.open("rb") as log:
                log.seek(trace_start)
                commits = sum(b"wl_surface" in line and b".commit()" in line for line in log)
                assert commits >= len(observed), "surface commit trace incomplete"

            before = cpu_ticks(client.pid)
            (work / "replay").touch()
            stress_started = []
            wait_for(lambda: (work / "replay-started").exists(), "replay start")
            if args.replays >= 20:
                for _ in range(3):
                    with subprocess.Popen([str(args.keyboard), "--timestamp", "a"],
                                          env=env, stdout=subprocess.PIPE, text=True) as key:
                        stress_started.append(int(key.stdout.readline()))
                        assert key.wait(timeout=5) == 0
            visible_end = visible(81, timeout=300)
            wait_for(lambda: (work / "replay-done").exists(), "replay completion")
            total, started, ended = map(int, (work / "replay-done").read_text().split())
            stress_latency = []
            for index, sent in enumerate(stress_started):
                wait_for(lambda: (work / f"stress-{index}").exists(), "stress key receipt")
                received = int((work / f"stress-{index}").read_text())
                if started <= sent <= received <= ended:
                    stress_latency.append((received - sent) / 1e6)
            cpu = (cpu_ticks(client.pid) - before) / os.sysconf("SC_CLK_TCK")
            status = Path(f"/proc/{client.pid}/status").read_text()
            peak = next(line.split()[1] for line in status.splitlines() if line.startswith("VmHWM:"))
            print(f"{width}x{height} ({(work/'geometry').read_text()} cells): "
                  f"idle screenshot median {statistics.median(capture_ms):.2f} ms; "
                  f"key-to-PTY median/max {statistics.median(key_to_pty):.2f}/{max(key_to_pty):.2f} ms; "
                  f"key-to-visible median/max {statistics.median(key_to_visible):.2f}/{max(key_to_visible):.2f} ms; "
                  f"sampled {len(observed)}/60 full-screen markers, {commits} surface commits; "
                  f"replayed {total} bytes in {(ended-started)/1e9:.3f} s; "
                  f"final marker delay {(visible_end-ended)/1e6:.2f} ms; "
                  f"client CPU {cpu:.2f} s, peak RSS {peak} KiB", flush=True)
            if stress_latency:
                print(f"  key to PTY during output: median/max {statistics.median(stress_latency):.2f}/"
                      f"{max(stress_latency):.2f} ms ({len(stress_latency)}/3 keys before drain)", flush=True)
            elif stress_started:
                print("  replay drained before a stress key reached the PTY", flush=True)
            if args.dictionary:
                before = cpu_ticks(client.pid)
                (work / "dictionary").touch()
                visible_end = visible(82, timeout=300)
                wait_for(lambda: (work / "dictionary-done").exists(), "dictionary completion")
                total, started, ended = map(int, (work / "dictionary-done").read_text().split())
                cpu = (cpu_ticks(client.pid) - before) / os.sysconf("SC_CLK_TCK")
                print(f"dictionary: {total} PTY bytes in {(ended-started)/1e9:.3f} s, "
                      f"final marker delay {(visible_end-ended)/1e6:.2f} ms, client CPU {cpu:.2f} s", flush=True)
            (work / "exit").touch()
            assert client.wait(timeout=10) == 0
        finally:
            if client and client.poll() is None:
                client.terminate()
                client.wait(timeout=10)
            compositor.terminate()
            compositor.wait(timeout=10)


if __name__ == "__main__":
    if sys.argv[1] == "--child":
        child(Path(sys.argv[2]), int(sys.argv[3]), sys.argv[4])
    else:
        parser = argparse.ArgumentParser(description=__doc__)
        parser.add_argument("binary", type=lambda p: Path(p).resolve())
        parser.add_argument("keyboard", type=lambda p: Path(p).resolve())
        parser.add_argument("output", type=lambda p: Path(p).resolve())
        parser.add_argument("--replays", type=int, default=400)
        parser.add_argument("--dictionary", type=lambda p: Path(p).resolve(),
                            help="british-english-huge dictionary for the original 100-pass test")
        args = parser.parse_args()
        if args.replays < 1:
            parser.error("--replays must be positive")
        if args.dictionary is None:
            default_dictionary = Path("/usr/share/dict/british-english-huge")
            if default_dictionary.is_file():
                args.dictionary = default_dictionary
            else:
                print("Dictionary workload skipped: british-english-huge is unavailable", flush=True)
        for width, height in ((724, 484), (1920, 1080), (3840, 2160)):
            measure(args, width, height)
