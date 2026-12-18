#!/usr/bin/env bash
# Copyright (C) 2026 The Silver Age.
# SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail
cd "$(dirname "$0")/../.."
build=${1:?absolute build directory required}
stage=$(mktemp -d)
trap 'rm -rf "$stage"' EXIT
make BUILD="$build" PREFIX=/usr DESTDIR="$stage" install
test "$(find "$stage" -type f)" = "$stage/usr/bin/fullterm"
cmp "$build/fullterm" "$stage/usr/bin/fullterm"
test -x "$stage/usr/bin/fullterm"
test "$("$stage/usr/bin/fullterm" --version)" = "fullterm $(cat version.txt)"
make PREFIX=/usr DESTDIR="$stage" uninstall
test -z "$(find "$stage" -type f)"
echo "Binary-only installation and removal passed"
