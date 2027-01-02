/* SPDX-License-Identifier: GPL-3.0-or-later
 * src/safe.c: stopping a game that somebody else has stopped. */
#include <signal.h>
#include <stdio.h>
#include <sys/wait.h>
#include <unistd.h>
#include "../src/plat.h"
int g_notices;
static int bad; static void check(const char *n, int ok) { bad += !ok; printf("%s    %s\n", ok ? "ok  " : "FAIL", n); }
static int held(int p) { usleep(20000); return plat_held(p); }
int main(void) {
  static const struct { const char *n; int is; } names[] = {{"eboot.bin", 1}, {"second.self", 1}, {"game.elf", 2}, {"SceShellUI", 0}, {"SceRedisServer.bin", 0}, {"mini-syscore.elf", 2}, {"orbis_audiod", 0}, {"", 0}, {"a.b.bin", 1}}; int right = 1;
  for(unsigned i = 0; i < sizeof(names) / sizeof(*names); i++) right &= plat_game_file(names[i].n) == names[i].is;
  check("which processes may be a game, or a program that it starts in its place", right);
  int p = fork(); if(!p) for(;;) usleep(1000);
  check("a game that runs", held(p) == 0); plat_freeze(p, 1); check("... stopped, and at once", plat_held(p) == 1);
  plat_freeze(p, 1); plat_freeze(p, 0); check("... two times: stays until the last lets go", held(p) == 1); plat_freeze(p, 0); check("... goes on", held(p) == 0);
  kill(p, SIGSTOP); usleep(20000); plat_freeze(p, 1); plat_freeze(p, 0); check("one that somebody else has stopped: stays so", held(p) == 1); kill(p, SIGCONT);
  check("... until that one lets go", held(p) == 0); plat_freeze(p, 0); plat_freeze(p, 1); plat_freeze(p, 0); check("... and ours after it as always", held(p) == 0);
  kill(p, SIGKILL); waitpid(p, NULL, 0); plat_freeze(p, 1); plat_freeze(p, 0); check("one that has ended", plat_held(p) == -1); return bad;
}
