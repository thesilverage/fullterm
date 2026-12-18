#!/usr/bin/env bash
# Copyright (C) 2026 The Silver Age.
# SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail
cd "$(dirname "$0")/.."
capture=${1:?absolute capture executable path required}
tmp=$(mktemp -d)
cp parser_errors.sh parser_tests.sh "$tmp"
# Preserve the log on failure and report the directory to aid debugging.
echo "Parser test logs: $tmp"
TERM=xterm-256color LC_ALL=C.UTF-8 "$capture" "$tmp/parser_errors.sh" child
if [[ -s "$tmp/parser_errors.log" ]]; then
    cat "$tmp/parser_errors.log"
    exit 1
fi
echo "Parser errors: all upstream assertions passed"
