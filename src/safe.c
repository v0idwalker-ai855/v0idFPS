/* SPDX-License-Identifier: GPL-3.0-or-later
 * For the safety of the console: which game was running when it went off, what
 * the log said until then, and games that somebody else has stopped. */
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "plat.h"

/* When the console was started, in seconds. Not exact: less than a minute apart is the same start */
long long booted(void) { char *e = getenv("VF_BOOT"); return e ? atoll(e) : (long long)time(NULL) - (long long)(plat_ms() / 1000); }

/* Notes on the disk that say which game it is: with pictures in between, in its first minutes, running at all. One that is still there after another
 * start of the console: it went off meanwhile, or was switched off (which for the last one says nothing) */
static const char *const names[NOTES] = {"between.on", "start.on", "run.on", "vrr.on"};
static char now[NOTES][10];
static void path_of(char *p, size_t n, const char *file) { snprintf(p, n, "%s/data/VoidFPS/%s", plat_root(), file); }
void note_set(int k, const char *tid) {
  char p[160]; path_of(p, sizeof(p), names[k]);
  if(!strcmp(now[k], tid)) return;
  snprintf(now[k], sizeof(now[k]), "%s", tid);
  FILE *f = tid[0] ? fopen(p, "w") : NULL;
  if(!f) { unlink(p); return; }
  fprintf(f, "%s %lld\n", tid, booted()); fflush(f); fsync(fileno(f)); fclose(f);
}
static int left(int k, char tid[10], int take) {
  char p[160]; long long was; path_of(p, sizeof(p), names[k]);
  FILE *f = fopen(p, "r"); if(!f) return 0;
  int n = fscanf(f, "%9s %lld", tid, &was); fclose(f); if(take) unlink(p);
  return n == 2 && llabs(booted() - was) >= 60;
}
int note_lost(int k, char tid[10]) { return left(k, tid, 1); }

/* The log of the time before the console went off is all there is to find out why, and starting this program two times would have it gone. It gets a
 * name of its own, before the new log begins. The one before that stays as well. 1 = there was one; last: its last line */
#define TAIL (256 << 10)
int log_keep(char *last, size_t n) {
  char p[160], to[160], old[160], tid[10], h[400] = ""; int any = 0, w = 0; long long when; last[0] = 0;
  for(int k = 0; k < NOTES; k++) if(left(k, tid, 0)) { any++; w += snprintf(h + w, sizeof(h) - (size_t)w, ", %s %s", names[k], tid); }
  if(!any) return 0;
  path_of(p, sizeof(p), "log.txt"); path_of(to, sizeof(to), "log.lost.txt"); path_of(old, sizeof(old), "log.lost.old.txt");
  FILE *f = fopen(to, "r"); int done = f && fscanf(f, "start %lld", &when) == 1 && llabs(booted() - when) < 60; if(f) fclose(f);
  if(done || !(f = fopen(p, "rb"))) return 0;                /* kept already, by a copy that went on to start another version */
  char *b = malloc(TAIL + 1); size_t k = 0, from = 0;
  if(b) { fseek(f, 0, SEEK_END); long len = ftell(f), at = len > TAIL ? len - TAIL : 0; fseek(f, at, SEEK_SET); k = fread(b, 1, TAIL, f); if(at) { while(from < k && b[from++] != '\n') {} } }
  fclose(f);
  while(k > from && (!b[k - 1] || b[k - 1] == '\n')) k--;      /* what was not on the disk yet may read as zeros */
  if(k <= from) { free(b); return 0; }
  size_t s = k; while(s > from && b[s - 1] != '\n') s--;
  snprintf(last, n, "%.*s", (int)(k - s), b + s);
  rename(to, old); f = fopen(to, "wb"); int ok = 0;
  if(f) { fprintf(f, "start %lld. The console went off, or was switched off, with a game running%s. The log until then:\n", booted(), h); fwrite(b + from, 1, k - from, f); fputc('\n', f); ok = !fflush(f) && !fsync(fileno(f)) && !ferror(f); fclose(f); }
  free(b); return ok;
}

/* Stops a game for a moment. Other programs do the same: one that is stopped already stays so afterwards, whoever did that lets it go. May be called
 * again for the same game before it is let go. */
void plat_freeze(int pid, int on) {
  static int who, deep, theirs;
  if(on) {
    if(deep && who == pid) { deep++; return; }
    who = pid; deep = 1; theirs = plat_held(pid) > 0;
    if(theirs || kill(pid, SIGSTOP)) return;
    for(int i = 0; i < 50 && !plat_held(pid); i++) usleep(1000);      /* it is on its way out of the system first */
  } else if(who == pid && deep && !--deep) { who = 0; if(!theirs) kill(pid, SIGCONT); }
}
