/* Copyright (C) 2026 The Silver Age.
 * Derived from Zutty, Copyright (C) 2020 Tom Szilagyi.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef FULLTERM_PTY_H
#define FULLTERM_PTY_H
#include <sys/types.h>
#include <stdbool.h>
int pty_open(int *slave);
bool pty_resize(int fd, int cols, int rows);
pid_t pty_spawn(int *master, int cols, int rows, char *const argv[]);
/* Returns child pid on exit, 0 while running, -1 on error. */
pid_t pty_reap(pid_t child, int *status);
#endif
