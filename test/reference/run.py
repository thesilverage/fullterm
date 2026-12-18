#!/usr/bin/env python3
# Copyright (C) 2026 The Silver Age.
# SPDX-License-Identifier: GPL-3.0-or-later
"""Replay upstream output and focused transcripts against a capture executable."""
import argparse
import gzip
import os
from pathlib import Path
import subprocess
import tempfile

HERE = Path(__file__).resolve().parent
TEST = HERE.parent

def cases():
    env = dict(os.environ, TERM="xterm-256color", LC_ALL="C.UTF-8",
               COLUMNS="80", LINES="24")
    # Run output-producing scripts with deterministic input and no UI delays.
    for pattern in ("sgr_inc_*.sh", "margins_inc_*.sh", "tabs_inc_*.sh",
                    "scrollback_inc_*.sh", "parser_inc_*.sh",
                    "nonascii_inc.sh", "wraptest_inc.sh", "title_inc_[0-9]*.sh"):
        for script in sorted(TEST.glob(pattern)):
            with tempfile.TemporaryDirectory() as tmp:
                data = subprocess.check_output(
                    ["bash", "-c", 'sleep(){ :; }; touch(){ printf "\\000SNAP\\000"; }; read(){ printf "\\000SNAP\\000"; builtin read "$@"; }; reset(){ printf "\\033c"; }; source "$1"',
                     "fixture", str(script)], input=b"\n"*8, cwd=tmp, env=env)
            chunks = data.split(b"\x00SNAP\x00")
            for index in range(1, len(chunks)):
                yield f"{script.stem}_checkpoint{index}", b"".join(chunks[:index]).replace(b"\n", b"\r\n"), "none"
            data = b"".join(chunks)
            yield script.stem, data.replace(b"\n", b"\r\n"), "none"
            if script.name.startswith("scrollback"):
                yield script.stem + "_history", data.replace(b"\n", b"\r\n"), "history"
    lines = (TEST / "UTF-8-test.txt").read_bytes().splitlines(keepends=True)
    for offset in (63, 89, 112, 132, 152, 171, 203, 226, 245, 286):
        yield f"utf8_{offset}", b"".join(lines[offset-1:offset+22]).replace(b"\n", b"\r\n"), "none"
    yield "utf8", (TEST / "UTF-8-test.txt").read_bytes().replace(b"\n", b"\r\n"), "none"
    for name in ("fonttest_inc_01", "vtscript"):
        yield name, gzip.decompress((TEST / (name + ".gz")).read_bytes()), "none"
    yield "selection", "hello 界 world\r\nsecond line".encode(), "selection"
    yield "replies", b"\x1b[6n\x1b[c\x1b[>c\x1b[?2004h\x1b[?1h", "keys"
    yield "key_table", b"", "key_table"
    yield "key_table_application", b"\x1b[?1h\x1b=", "key_table"
    yield "incomplete_rgb", b"\x1b[38;2;10;20;30mA\x1b[0m\x1b[38;2mB\x1b[0m\x1b[48;2;40;50;60mC\x1b[0m\x1b[48;2mD", "none"
    yield "wide_overwrite", "界\rX".encode(), "none"

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("capture", type=Path)
    parser.add_argument("--intended", action="store_true",
                        help="compare the two known bugs against corrected expectations")
    args = parser.parse_args()
    failures = []
    with tempfile.TemporaryDirectory() as tmp:
        for name, data, action in cases():
            path = Path(tmp) / "input"
            path.write_bytes(data)
            actual = subprocess.check_output([str(args.capture.resolve()), str(path), action], timeout=60)
            fixture = HERE / "fixtures" / (name + ".txt")
            if args.intended and name in ("incomplete_rgb", "wide_overwrite"):
                fixture = HERE / "intended" / (name + ".txt")
            if actual != fixture.read_bytes():
                failures.append(name)
            print(name, "FAIL" if name in failures else "OK")
    return bool(failures)

if __name__ == "__main__":
    raise SystemExit(main())
