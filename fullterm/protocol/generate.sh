#!/bin/sh
# Copyright (C) 2026 The Silver Age.
# SPDX-License-Identifier: GPL-3.0-or-later
set -eu
cd "$(dirname "$0")"
scanner=${WAYLAND_SCANNER:-wayland-scanner}
test "$("$scanner" --version 2>&1)" = "wayland-scanner 1.26.0"
for xml in *.xml; do
    name=${xml%.xml}
    "$scanner" client-header "$xml" "$name-client.h"
    "$scanner" private-code "$xml" "$name.c"
done
