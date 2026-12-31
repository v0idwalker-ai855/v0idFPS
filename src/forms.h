/* SPDX-License-Identifier: GPL-3.0-or-later
 * The usual ways in which a game holds itself at 30, looked for in its code. Only reads. See forms.c. */
#pragma once
#include <stdint.h>
int forms_vars(int pid, uint64_t *out, int max);       /* once that is 2: the variables that the game's code sets to 30.0 and that say so now */
int forms_look(int pid, uint64_t base, const char *tid, int step);      /* again with what it returned until that is 2 */
