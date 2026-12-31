/* SPDX-License-Identifier: GPL-3.0-or-later
 * src/kmods.c against a pretend list: an address that is not there "switches the console off". */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/kmods.h"
#define K 0xffff812340000000ull
static uint8_t mem[64][4096]; static int here[64], reads, dead, turn, when;
static int rd(uint64_t a, void *to, size_t n) {
  reads++; if(when && reads == when) turn = 1;
  if(turn == 1) { turn = 2; memset(mem[3], 0xdb, 4096); memset(mem[2] + 512, 0x5a, 512); }           /* taken away in the middle of it */
  for(size_t i = 0; i < n; i++) { uint64_t o = a + i - K, p = o >> 12; if(a < K || p >= 64 || !here[p]) { dead = 1; return -1; } ((uint8_t *)to)[i] = mem[p][o & 4095]; }
  return 0;
}
static void q(int p, int o, uint64_t v) { memcpy(mem[p] + o, &v, 8); }
static void build(void) {
  memset(mem, 0, sizeof(mem)); memset(here, 0, sizeof(here)); here[1] = here[2] = here[3] = here[5] = here[6] = 1; turn = reads = dead = when = 0;
  q(1, 0, K + 0x2000); static const char *const n[] = {"/app0/eboot.bin", "/common/lib/libkernel.sprx", "/common/lib/libSceVideoOut.sprx", "/app0/late.prx"};
  for(int i = 0; i < 4; i++) {
    int p = i < 2 ? 2 : 3, o = i & 1 ? 512 : 0; uint64_t next = i == 3 ? 0 : K + (uint64_t)(i + 1 < 2 ? 2 : 3) * 4096 + ((i + 1) & 1 ? 512 : 0);
    q(p, o, next); q(p, o + 40, (uint64_t)i); q(p, o + 48, 0x800000000ull + (uint64_t)i * 0x1000000); q(p, o + 56, 0x100000); q(p, o + 328, K + 0x5000 + (uint64_t)i * 128);
    int at = 4096 - (int)strlen(n[i]) - 1 - (3 - i) * 64; memcpy(mem[6] + at, n[i], strlen(n[i]) + 1); q(p, o + 8, K + 0x6000 + (uint64_t)at);             /* the last one ends where the page does, nothing behind it */
    q(5, i * 128 + 40, K + 0x5800); q(5, i * 128 + 48, 48); q(5, i * 128 + 56, K + 0x5900); q(5, i * 128 + 64, 32);
  }
  uint32_t s = 5; memcpy(mem[5] + 0x818, &s, 4); q(5, 0x820, 0x1230); memcpy(mem[5] + 0x905, "abcdefghijk#A", 14);
}
static int bad; static void check(const char *n, int ok) { bad += !ok; printf("%s    %s\n", ok ? "ok  " : "FAIL", n); }
int main(void) {
  static kmods_t k; build();
  int r = kmods_walk(&k, K + 0x1000, rd);
  check("the libraries of a game: all found, nothing read that is not there", !r && !dead && k.n == 4 && kmods_find(&k, "late.prx") && kmods_find(&k, "eboot.bin")->base == 0x800000000ull);
  check("... a function", kmods_symbol(&k, "libSceVideoOut.sprx", "abcdefghijk", rd) == 0x802001230ull && !dead); r = reads;
  check("... asked again: known, nothing is read", kmods_symbol(&k, "libSceVideoOut.sprx", "abcdefghijk", rd) == 0x802001230ull && reads == r && !kmods_symbol(&k, "none.prx", "abcdefghijk", rd));
  int fine = 1, all = 0; kmods_forget(&k); build(); kmods_walk(&k, K + 0x1000, rd); kmods_symbol(&k, "late.prx", "abcdefghijk", rd); all = reads;
  for(int i = 1; i <= all; i++) { kmods_forget(&k); build(); when = i; kmods_walk(&k, K + 0x1000, rd); kmods_symbol(&k, "late.prx", "abcdefghijk", rd); fine &= !dead; if(dead) printf("      at %d\n", i); }
  check("the list changes at any moment while it is read: never an address that is not there", fine);
  build(); q(3, 0, K + 0x2000); check("a list that goes round: left", kmods_walk(&k, K + 0x1000, rd) && !dead);
  check("no address of the system's", !kmods_kernel(0, 8) && !kmods_kernel(0xdbdbdbdbdbdbdbdbull, 8) && !kmods_kernel(~7ull, 8) && !kmods_kernel(0x880000000ull, 8) && kmods_kernel(K, 8));
  { kmod_t m = {0}; strcpy(m.name, "eboot.bin"); m.size = 0x2d84000; uint64_t e[3] = {0x2800000, 0x3184000, 0x900000000};
    check("a game built for one fixed place: begins at 0x400000 and ends where its memory does", kmods_base(&m) == 0x400000 && kmods_top(&m, e, 3) == 0x3184000);
    e[1] = 0x2d84000; check("... its size counted from 0", kmods_top(&m, e, 3) == 0x2d84000);
    e[0] = 0x3184000; check("... both fit: not certain", !kmods_top(&m, e, 3)); check("... none fits: not certain", !kmods_top(&m, e + 2, 1) && !kmods_top(&m, NULL, 0));
    m.size = 0; check("... not loaded yet", !kmods_base(&m) && !kmods_top(&m, e, 3)); m.size = 0x2d84000; strcpy(m.name, "x.prx"); check("... a library without a place: not loaded", !kmods_base(&m) && !kmods_top(&m, e, 3));
    m.base = 0x900000000; check("... any other: as always", kmods_base(&m) == 0x900000000 && kmods_top(&m, NULL, 0) == 0x902d84000); }
  kmods_forget(&k); return bad;
}
