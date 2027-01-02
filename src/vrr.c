/* SPDX-License-Identifier: GPL-3.0-or-later
 * A changing refresh rate (VRR) for games whose file does not ask for it.
 *
 * The system's shell (SceShellCore) reads what a game may do from its file when the game is started, and decides by that whether the output changes its
 * refresh rate with the game. The word in the kernel that plat_allow_120 writes comes too late for it. So the one call in the shell that gets those
 * words goes through a few instructions of ours, which put in "120 Hz" and "VRR" and change nothing else.
 *
 * Where that call is (the patterns), which word it is on which system, and that it works, is from ps-patch-system (illusionyy and contributors) and
 * ps5-force-120hz (dsancalm), both Apache-2.0. Theirs is a larger piece of code in the place of the shell's eh_frame; this one is 64 bytes in the room
 * behind its last function, and its constants are inside of the instructions, as that code may not be readable for itself. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include "game.h"
#include "main.h"
#include "plat.h"
#include "vrr.h"

int g_vrr, g_vrr_state;
#define BITS 0x40040u                   /* 120 Hz; a changing refresh rate */
#define STUB 64
static const struct { const char *p; int at, four; } calls[] = {
  {"e8 ? ? ? ? 48 8b 85 ? ? ? ? 4c 89 ? ? 89 ? 48 8b 70 10 e8 ? ? ? ?", 22, 0},                                           /* 3.00 to 8.60 */
  {"49 8b 76 10 4c 89 ef 4c 89 e2 e8 ? ? ? ? 85 c0 0f 89", 10, 0},                                                         /* 7.xx */
  {"48 8b 85 ? ? ? ? 48 8d 75 ? 4c 89 ef 4c 89 ? 48 8b 50 10 e8 ? ? ? ? 41 89 ?", 21, 1},                                 /* 9.00 to 10.60 */
  {"49 8b 55 10 48 8b bd ? ? ? ? 48 8d 75 ? 4c 89 e1 e8 ? ? ? ? 41 89 c6", 18, 1},                                        /* 11.00 and later */
  {"49 8b 55 10 48 8b bd ? ? ? ? 48 8b 8d ? ? ? ? 48 8d 75 ? e8 ? ? ? ? 41 89 c6", 22, 1},                                 /* 12.00 and later */
  {"49 8b 57 10 48 8b bd ? ? ? ? 4c 8d 73 10 48 8d 75 ? 4c 89 f1 e8 ? ? ? ? 41 89 c7", 22, 1},                            /* 14.40 and later */
  {"49 8b 76 10 48 8b bd ? ? ? ? 4c 89 e2 e8 ? ? ? ? 85 c0 0f 89 5d 03 00 00", 14, 0},                                    /* 1.00 to 2.70 */
};
#define NCALL (int)(sizeof(calls) / sizeof(*calls))
static uint32_t word_at(uint32_t fw) {          /* the third of its words about what a game may do */
  fw >>= 16; return 8 + (fw < 0x200 ? 0x21c : fw < 0x1100 ? 0x26c : fw < 0x1300 ? 0x1f4 : 0x214);
}
typedef struct { uint8_t b[48]; uint8_t any[48]; int n; } pat_t;
static void parse(const char *s, pat_t *p) {
  p->n = 0; for(char *e; *s; s = e) { while(*s == ' ') s++; if(!*s) break; if(*s == '?') { p->any[p->n] = 1; p->b[p->n++] = 0; e = (char *)s + 1; } else { p->any[p->n] = 0; p->b[p->n++] = (uint8_t)strtoul(s, &e, 16); } }
}
static int fits(const uint8_t *b, const pat_t *p) { for(int i = 0; i < p->n; i++) if(!p->any[i] && b[i] != p->b[i]) return 0; return 1; }

/* push rdi; push rdx|rcx; sub rsp, 8; mov rax, orig; call rax; add rsp, 8; pop r11; pop r10; if(eax >= 0 && r11 && r10 && it is no part of the system)
 * *(r11 + word) |= bits; ret */
static int stub(uint8_t *c, uint64_t orig, uint32_t word, uint32_t bits, int four) {
  static const uint8_t in[] = {0x57, 0x52, 0x48, 0x83, 0xec, 8, 0x48, 0xb8}, mid[] = {0xff, 0xd0, 0x48, 0x83, 0xc4, 8, 0x41, 0x5b, 0x41, 0x5a, 0x85, 0xc0, 0x78, 30,
    0x4d, 0x85, 0xdb, 0x74, 25, 0x4d, 0x85, 0xd2, 0x74, 20, 0x41, 0x81, 0x3a, 'N', 'P', 'X', 'S', 0x74, 11, 0x41, 0x81, 0x8b};
  memset(c, 0xcc, STUB); memcpy(c, in, 8); if(four) c[1] = 0x51;
  memcpy(c + 8, &orig, 8); memcpy(c + 16, mid, sizeof(mid)); int n = 16 + (int)sizeof(mid);
  memcpy(c + n, &word, 4); memcpy(c + n + 4, &bits, 4); c[n + 8] = 0xc3; return n + 4;          /* where the bits are */
}
_Static_assert(16 + 36 + 9 <= STUB, "size");

static int s_pid, s_four; static uint64_t s_at, s_orig; static uint32_t s_word, s_bits; static uint64_t again, calm;
static int fail(const char *why) { plat_log("VRR: %s. Nothing changed", why); g_vrr_state = 2; return 0; }
/* While the shell stands still: a call is changed in one go, and nobody is in the middle of it */
static int put(int pid, uint64_t at, const void *b, size_t n) { plat_freeze(pid, 1); int r = plat_write_code(pid, at, b, n); plat_freeze(pid, 0); return !r; }
static int tell(uint32_t bits) {
  uint8_t c[STUB]; stub(c, s_orig, s_word, bits, s_four);
  if(!put(s_pid, s_at, c, STUB)) { plat_log("VRR: could not be switched"); return 0; }
  s_bits = bits; plat_log("VRR: %s", bits ? "games are allowed to have it, from their next start on" : "no longer allowed by us"); return 1;
}

static int hook(void) {
  static uint8_t b[0x10000 + 64]; static vma_t v[4096]; uint64_t base = 0, size = 0, site = 0, from = 0, to = 0, where[NCALL] = {0}; int pid = plat_shell(&base, &size), n, hit[NCALL] = {0}, hits = 0, four = 0; uint32_t fw = plat_fw();
  if(!pid || !base || !size) return fail("the system's shell was not found");
  n = plat_vmas(pid, v, 4096);
  for(int i = 0; i < n && !from; i++) if(v[i].start == base && size && v[i].prot & P_X) { from = v[i].start; to = v[i].end; for(int k = i + 1; k < n && v[k].start == to && v[k].prot & P_X; k++) to = v[k].end; }
  if(!from || to - from > 256ull << 20) return fail("the code of the system's shell was not found");
  if(!plat_code_open(pid, from) && (plat_shell_open(pid, from, to - from) || !plat_code_open(pid, from))) return fail("the code of the system's shell cannot be read");
  static pat_t p[NCALL]; for(int i = 0; i < NCALL; i++) parse(calls[i].p, &p[i]);
  for(uint64_t a = from; a < to; a += 0x10000) {
    size_t len = to - a < sizeof(b) ? to - a : sizeof(b); if(plat_read(pid, a, b, len)) continue;
    for(size_t i = 0; i < 0x10000 && i + 40 <= len; i++) {
      if(b[i] != 0x49 && b[i] != 0x48 && b[i] != 0xe8) continue;
      for(int k = 0; k < NCALL; k++) if(fits(b + i, &p[k])) { hit[k]++; where[k] = a + i + (uint64_t)calls[k].at; }
    }
  }
  for(int k = 0; k < NCALL && !hits; k++) if(hit[k]) { hits = hit[k]; site = where[k]; four = calls[k].four; }          /* in the order in which those programs look */
  plat_log("VRR: system software 0x%x, the shell's code is %llu KB, the place was found %d times%s%llx", fw, (unsigned long long)(to - from) >> 10, hits, hits ? ", at +0x" : " ", (unsigned long long)(site ? site - base : 0));
  if(hits != 1) return fail(hits ? "more than one place looks like it" : "the place is not known on this system software");
  int32_t d; if(plat_read(pid, site + 1, &d, 4)) return fail("it cannot be read");
  uint64_t orig = site + 5 + (uint64_t)(int64_t)d, at = 0; uint32_t word = word_at(fw); uint8_t c[STUB], old[STUB], was[STUB];
  if(orig < from || orig >= to) return fail("the place leads to another program already"), g_vrr_state = 3, 0;
  if(!plat_read(pid, orig, old, STUB)) {          /* ours, of an earlier copy of this program */
    uint64_t real; memcpy(&real, old + 8, 8); uint32_t bits; memcpy(&bits, old + 56, 4);
    stub(c, real, word, bits, four); if(!memcmp(c, old, STUB) && real >= from && real < to) { s_pid = pid; s_at = orig; s_orig = real; s_word = word; s_four = four; s_bits = bits; plat_log("VRR: an earlier copy of v0idFPS has done it"); return 1; }
  }
  uint8_t tail[0x400]; if(plat_read(pid, to - sizeof(tail), tail, sizeof(tail))) return fail("there is no room");
  size_t room = 0; while(room < sizeof(tail) && !tail[sizeof(tail) - 1 - room]) room++;
  if(room < STUB + 32) return fail("there is no room");
  at = to - STUB; int64_t far = (int64_t)at - (int64_t)(site + 5); d = (int32_t)far; if(far != d) return fail("there is no room near enough");
  stub(c, orig, word, 0, four);
  plat_log("VRR: next: 64 bytes of ours go to +0x%llx of the system's shell, and the call goes there", (unsigned long long)(at - base)); plat_log_sync();
  if(!put(pid, at, c, STUB) || plat_read(pid, at, was, STUB) || memcmp(was, c, STUB)) return fail("it cannot be written");
  uint8_t e[5] = {0xe8}; memcpy(e + 1, &d, 4);
  if(!put(pid, site, e, 5)) return fail("the call cannot be written");
  s_pid = pid; s_at = at; s_orig = orig; s_word = word; s_four = four; s_bits = 0; return 1;
}

void vrr_start(void) {
  char t[10]; if(!note_lost(NOTE_VRR, t) || !g_vrr) return;
  g_vrr = 0; g_vrr_state = 4; config_save(); plat_log("VRR: the console went off as it was switched on, so it is off now");
}
void vrr_step(uint64_t now) {
  int want = g_vrr && g_hz && g_active;
  if(calm && now > calm) { calm = 0; note_set(NOTE_VRR, ""); }
  if(!g_vrr && g_vrr_state != 4) g_vrr_state = 0;
  if(now < again) return;
  again = now + 1000;
  if(s_pid && !plat_alive(s_pid)) s_pid = 0;
  if(!s_pid) {
    if(!want || g_vrr_state > 1) return;
    for(int i = 0; i < ngames; i++) if(games[i].running) return;          /* it takes a moment, and is of no use for a game that runs */
    if(plat_other_hz()) { g_vrr_state = 3; plat_log("VRR: another program for it is running, left to that one"); return; }
    note_set(NOTE_VRR, "VRR"); calm = now + 60000;
    if(!hook()) { calm = 0; note_set(NOTE_VRR, ""); return; }
  }
  if((s_bits != 0) != want && !tell(want ? BITS : 0)) { g_vrr_state = 2; s_pid = 0; return; }
  if(g_vrr) g_vrr_state = 1;
}
void vrr_quit(void) { if(s_pid && s_bits && plat_alive(s_pid)) tell(0); }
