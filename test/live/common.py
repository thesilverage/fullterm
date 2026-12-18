# Copyright (C) 2026 The Silver Age.
# SPDX-License-Identifier: GPL-3.0-or-later
import time

def wait_for(check, description):
    deadline = time.monotonic() + 15
    while time.monotonic() < deadline:
        result = check()
        if result:
            return result
        time.sleep(0.1)
    raise RuntimeError(f"Timed out waiting for {description}")
