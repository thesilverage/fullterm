#!/usr/bin/env bash
# Copyright (C) 2026 The Silver Age.
# SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail
cd "$(dirname "$0")/../.."
out=${1:?output directory required}
mkdir -p "$out"
font="$REFERENCE_FONT_PATH/IBMPlexMono"
"${RENDER_CHECK:-build/fullterm/render-check}" "$font-Regular.ttf" "$font-Bold.ttf" "$font-Italic.ttf" "$font-BoldItalic.ttf" "$out"
for name in decorations selection; do
    compare -metric AE -fuzz 0.4% "$out/$name.ppm" "test/reference/fixtures/$name.png" null:
done
