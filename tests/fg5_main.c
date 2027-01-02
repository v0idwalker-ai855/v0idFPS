/* SPDX-License-Identifier: GPL-3.0-or-later
 * src/fg5.c against tests/fg5_game.c, without the rest of the program.
 * argv: pid tid code note near old. Input: W/w switched on or off, M/m may run or not, B/b the TV runs at 120 Hz and that is wanted, q = end. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/select.h>
#include <unistd.h>
#include "../src/plat.h"
#include "../src/fg5.h"
int g_notices;
int main(int c, char **v) {
  if(c < 7) return 2;
  static fg5_t f; fg5_game_t g = {atoi(v[1]), atoi(v[6]), v[2], 0, plat_ms(), strtoull(v[3], 0, 16), strtoull(v[4], 0, 16), strtoull(v[5], 0, 16), 0, 0, 0}; int want = 1, may = 1, was = -1, fps = 0;
  g.base = plat_module(g.pid, "eboot.bin");
  for(;;) {
    struct timeval t = {0, 10000}; fd_set r; FD_ZERO(&r); FD_SET(0, &r); char ch;
    if(select(1, &r, NULL, NULL, &t) > 0) { if(read(0, &ch, 1) != 1 || ch == 'q') break; if(ch == 'W' || ch == 'w') want = ch == 'W'; if(ch == 'M' || ch == 'm') may = ch == 'M'; if(ch == 'B' || ch == 'b') g.fast = ch == 'B'; }
    int s = fg5_step(&f, &g, want, may, plat_ms());
    if(s != was || f.fps != fps) { printf("%d %d %d\n", s, f.fps, f.made); fflush(stdout); was = s; fps = f.fps; }
  }
  fg5_out(&f, g.pid); return 0;
}
