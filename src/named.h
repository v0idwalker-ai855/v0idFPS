/* SPDX-License-Identifier: GPL-3.0-or-later
 * An engine that names its settings, the most frames a second among them. See named.c. */
#pragma once
#include <stdint.h>
int  named_look(int pid, uint64_t base, const char *tid, int step);      /* again with what it returned until that is 2 (another engine), 3 (found) or 4 (that engine, but its object is not there yet: again later) */
int  named_set(int pid, const char *tid, float fps);                     /* 0 = what it had. 1 = it is as wanted, 0 = not possible */
