/* SPDX-License-Identifier: GPL-3.0-or-later
 * A summary at the end of the log. What a game did is gone from everywhere else once it is closed, so it is kept here for the last three. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "main.h"
#include "game.h"
#include "hz.h"
#include "fg5.h"
#include "sum.h"
#define KEPT 3
#define WARMUP 20                        /* seconds that do not count: it is loading */
typedef struct { char tid[10]; uint64_t at, from, next; int secs, n, low, high, last; double sum; int eng, state, slow, own, hz, hz_why, want_hz, hz_out, fg, fgs, gen, res, other, lifted, counts, heat, on, guard; } sum_t;
static sum_t s_[KEPT];

void sum_see(const game_t *g, int other, int lifted, int counts) {
  uint64_t now = plat_ms(); sum_t *s = NULL; int k = 0;
  for(int i = 0; i < KEPT; i++) { if(!strcmp(s_[i].tid, g->tid)) s = &s_[i]; if(s_[i].at < s_[k].at) k = i; }
  if(!s || now - s->at > 5000) { if(!s) s = &s_[k]; memset(s, 0, sizeof(*s)); memcpy(s->tid, g->tid, 10); s->from = now; s->low = 9999; }
  if(now < s->next) return;
  s->next = now + 1000; s->at = now; s->secs = (int)((now - s->from) / 1000);
  s->eng = g->engine; s->state = g->state; s->slow = g->slow; s->own = g->own_limit; s->hz = g->hz_state; s->hz_why = g->hz_why; s->want_hz = game_hz(g); s->hz_out = g->hz_out; s->fg = g->fg; s->fgs = g->fgs; s->gen = g->gen; s->res = g->res;
  s->other |= other; s->lifted = lifted; s->counts = counts; s->on = game_on(g); s->guard = g->guard; if(g_temp > s->heat) s->heat = g_temp;
  if(g->fps > 0) s->last = g->fps;
  if(g->fps > 0 && s->secs >= (getenv("VF_USUAL") ? 3 : WARMUP)) { s->n++; s->sum += g->fps; if(g->fps < s->low) s->low = g->fps; if(g->fps > s->high) s->high = g->fps; }
}

static const char *hz_text(const sum_t *s) {
  if(!s->want_hz) return "not wanted";
  if(s->hz_out >= 90 && s->hz_why == HZ_FINE) return "on";
  static const char *const t[] = {"on", "waiting for it", "the screen or the system does not have them", "refused by the system", "the system answered with an error", "accepted, but the screen stays at 60 Hz", "no room in the game for it", "not for this game, it can freeze",
    "too slow for them, a steady 60", "no answer", "too fast with them", "too hot", "its engine allows 60", "its limit is on", "asked for too late, start the game again"};
  return s->hz_why >= 0 && s->hz_why < (int)(sizeof(t) / sizeof(*t)) ? t[s->hz_why] : "?";
}
/* The one thing that says most about why it is not faster */
static const char *why(const sum_t *s) {
  int mean = s->n ? (int)(s->sum / s->n + .5) : s->last;
  if(!s->on) return "switched off for this game";
  if(s->slow == 1) return "it ran too fast without its limit and has it back";
  if(s->slow == 2) return "it can freeze without its limit and keeps it";
  if(s->state == ST_FAIL) return s->other ? "another program holds the place of its limit" : "its limit could not be lifted";
  if(s->state == ST_WAIT) return "not ready yet";
  if(!s->counts) return "its pictures cannot be counted";
  if(s->own || (s->lifted && mean >= 27 && mean <= 33)) return "its limit is off and it stays at 30: it most likely has a limit of its own inside, or is too heavy";
  if(s->state == ST_NOLIMIT) return "it does not ask the system for a frame rate";
  return s->lifted ? "nothing, its limit is off" : "its limit is on";
}
size_t sum_text(char *to, size_t max) {
  size_t k = 0; int order[KEPT], n = 0;
#define ADD(...) do { if(k < max) { int r_ = snprintf(to + k, max - k, __VA_ARGS__); k += r_ > 0 ? (size_t)r_ : 0; if(k > max) k = max; } } while(0)
  ADD("\n===== SUMMARY =====\nv0idFPS %s, system software %x.%02x\n", VERSION, plat_fw() >> 24, plat_fw() >> 16 & 255);
  for(int i = 0; i < KEPT; i++) if(s_[i].tid[0]) { int j = n++; while(j && s_[order[j - 1]].at < s_[i].at) { order[j] = order[j - 1]; j--; } order[j] = i; }
  if(!n) ADD("No game has run since it was started\n");
  for(int q = 0; q < n; q++) {
    const sum_t *s = &s_[order[q]]; const game_t *g = game_get(s->tid, 0);
    ADD("\n%s %s %s%s\n", s->tid, g ? g->ver : "", g ? g->name : "", plat_ms() - s->at < 5000 ? " (running)" : "");
    ADD("  Engine: %s. %s: %d min %02d s\n", s->eng == ENG_UNREAL ? "Unreal" : s->eng == ENG_UNITY ? "Unity" : "its own", s->tid[0] == 'C' ? "PS4 game" : "PS5 game", s->secs / 60, s->secs % 60);
    if(s->n) ADD("  FPS: %d on average, %d to %d\n", (int)(s->sum / s->n + .5), s->low, s->high); else if(s->last) ADD("  FPS: %d, too short to say more\n", s->last); else ADD("  FPS: not known\n");
    ADD("  What holds it: %s\n  120 Hz: %s\n", why(s), hz_text(s));
    if(s->fg) ADD("  Frame Gen: %s\n", s->fgs == 2 ? "on" : s->fgs == 5 ? "not needed" : s->fgs == 3 ? "not possible" : "wanted, not on");
    if(s->other) ADD("  Another program works on the frame rate of this game as well\n");
    if(s->heat > 0) ADD("  Hottest: %d degrees\n", s->heat);
  }
  return k;
}
