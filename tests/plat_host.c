/* SPDX-License-Identifier: GPL-3.0-or-later
 * The console, played by Linux: games are real processes, read and written
 * through /proc/<pid>/mem. */
#include <dirent.h>
#include <fcntl.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "../src/plat.h"
static void say(const char *k, const char *f, va_list a) { fprintf(stderr, "%s ", k); vfprintf(stderr, f, a); fputc('\n', stderr); }
void plat_log(const char *f, ...) { va_list a; va_start(a, f); say("[log]", f, a); va_end(a); }
void plat_log_sync(void) {}
void plat_notify(const char *f, ...) { va_list a; va_start(a, f); say("[notification]", f, a); va_end(a); }
void plat_banner(const char *t) { fprintf(stderr, "[banner] %s\n", t); }
void plat_start(void) {}
uint64_t plat_ms(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (uint64_t)t.tv_sec * 1000 + (uint64_t)t.tv_nsec / 1000000; }
int plat_other_hz(void) { char p[256]; int t = 0; snprintf(p, sizeof(p), "%s/f120", plat_root()); FILE *f = fopen(p, "r"); if(f) { if(fscanf(f, "%d", &t) != 1) t = 0; fclose(f); } return t; }
int plat_allow_120(int pid, const char *tid) { plat_log("%s: allowed to have 120 Hz, process %d", tid, pid); return 1; }
int plat_shell(uint64_t *base, uint64_t *size) { char p[256]; int pid = 0; unsigned long long a = 0, n = 0; snprintf(p, sizeof(p), "%s/shell", plat_root()); FILE *f = fopen(p, "r"); if(f) { if(fscanf(f, "%d %llx %llx", &pid, &a, &n) != 3) pid = 0; fclose(f); } *base = a; *size = n; return pid > 0 && plat_alive(pid) ? pid : 0; }
int plat_shell_open(int pid, uint64_t a, uint64_t n) { (void)pid; (void)a; (void)n; return -1; }
uint32_t plat_fw(void) { const char *f = getenv("VF_SHELL_FW"); return f ? (uint32_t)strtoul(f, NULL, 16) : 0x14230000u; }
int plat_app_words(int pid, uint32_t *o, int n) { for(int i = 0; i < n; i++) o[i] = (uint32_t)(i ? i : pid); return n; }
int plat_alive(int pid) { return !kill(pid, 0); }
int plat_held(int pid) { char p[64], s = 0; int r = -1; snprintf(p, sizeof(p), "/proc/%d/stat", pid); FILE *f = fopen(p, "r"); if(f) { if(fscanf(f, "%*d (%*[^)]) %c", &s) == 1) r = s == 'Z' || s == 'X' ? -1 : s == 'T' || s == 't'; fclose(f); } return r; }
const char *plat_root(void) { const char *r = getenv("VF_ROOT"); return r ? r : "/nonexistent"; }
/* a game is a process whose file in $VF_ROOT/run is <pid>, with lines "tid X", "mod NAME ADDR", "sym NAME ADDR" */
static uint64_t ask(int pid, const char *kind, const char *name, char *tid) {
  char p[256], l[256], a[16], b[128]; unsigned long long v = 0;
  snprintf(p, sizeof(p), "%s/run/%d", plat_root(), pid);
  FILE *f = fopen(p, "r"); if(!f) return 0;
  uint64_t r = 0;
  while(fgets(l, sizeof(l), f)) if(sscanf(l, "%15s %127s %llx", a, b, &v) >= 2 && !strcmp(a, kind)) {
    if(tid) { snprintf(tid, 10, "%s", b); r = 1; } else if(!strcmp(b, name)) r = v;
  }
  fclose(f); return r;
}
int plat_procs(proc_t *o, int max) {
  char p[256]; int n = 0; snprintf(p, sizeof(p), "%s/unlisted", plat_root()); if(!access(p, F_OK)) return 0;       /* one that is closing is not in the list for a while */
  snprintf(p, sizeof(p), "%s/run", plat_root());
  DIR *d = opendir(p); if(!d) return 0;
  for(struct dirent *e; (e = readdir(d)) && n < max;) { int pid = atoi(e->d_name); if(pid > 0 && plat_alive(pid) && ask(pid, "tid", "", o[n].tid)) { o[n].run = (uint32_t)ask(pid, "sym", "run", NULL); o[n++].pid = pid; } }
  closedir(d); return n;
}
uint64_t plat_module(int pid, const char *n) { return ask(pid, "mod", n, NULL); }
int plat_temp(void) { char p[256]; int t = -1; snprintf(p, sizeof(p), "%s/temp", plat_root()); FILE *f = fopen(p, "r"); if(f) { if(fscanf(f, "%d", &t) != 1) t = -1; fclose(f); } return t; }
int plat_open_page(void) { char p[256]; snprintf(p, sizeof(p), "%s/opened", plat_root()); FILE *f = fopen(p, "a"); if(f) { fputs("x", f); fclose(f); } return 0; }
void plat_temps(int *a, int *b) { *a = plat_temp(); *b = *a > 0 ? *a - 4 : -1; }
int plat_make_code(int pid, uint64_t va, size_t n) { static vma_t v[4096]; int k = plat_vmas(pid, v, 4096); for(int i = 0; i < k; i++) if(v[i].start == va) return v[i].end == va + n ? 0 : -1; return -1; }       /* like the console: only a piece of its own */
int plat_lang(void) { const char *l = getenv("VF_LANG"); return l ? atoi(l) : -1; }
int plat_in_module(int pid, uint64_t base, uint64_t va) { (void)pid; const char *e = getenv("VF_EDGE"); return va > base && !getenv("VF_HEAP") && (!e || va <= strtoull(e, NULL, 16)); }
uint64_t plat_top(int pid, uint64_t base) { (void)pid; (void)base; const char *e = getenv("VF_EDGE"); return e ? strtoull(e, NULL, 16) : 0; }
uint64_t plat_symbol(int pid, const char *lib, const char *s) { (void)lib; return ask(pid, "sym", s, NULL); }
int plat_vmas(int pid, vma_t *o, int max) {
  char p[64], l[512], pr[8]; int n = 0; unsigned long long a, b; snprintf(p, sizeof(p), "/proc/%d/maps", pid);
  const char *ms = getenv("VF_VMAS"); if(ms) usleep((unsigned)atoi(ms) * 1000);      /* on a console that takes its time with a big game */
  FILE *f = fopen(p, "r"); if(!f) return 0;
  while(fgets(l, sizeof(l), f) && n < max) if(sscanf(l, "%llx-%llx %7s", &a, &b, pr) == 3) { o[n].start = a; o[n].end = b; o[n++].prot = (pr[0] == 'r') | (pr[1] == 'w') << 1 | (pr[2] == 'x') << 2; }
  fclose(f); return n;
}
static int mem(int pid, uint64_t va, void *b, size_t n, int w) {
  char p[64]; snprintf(p, sizeof(p), "/proc/%d/mem", pid); int fd = open(p, w ? O_RDWR : O_RDONLY); if(fd < 0) return -1;
  ssize_t r = w ? pwrite(fd, b, n, (off_t)va) : pread(fd, b, n, (off_t)va); close(fd); return r == (ssize_t)n ? 0 : -1;
}
int plat_read(int pid, uint64_t va, void *b, size_t n) { return mem(pid, va, b, n, 0); }
int plat_code_open(int pid, uint64_t va) { uint8_t b[16], z[16] = {0}; return !getenv("VF_XOM") && !plat_read(pid, va, b, 16) && memcmp(b, z, 16); }
int plat_write_code(int pid, uint64_t va, const void *b, size_t n) { return plat_code_open(pid, va & ~0xfffull) || !getenv("VF_XOM") ? mem(pid, va, (void *)b, n, 1) : -2; }
int plat_write_data(int pid, uint64_t va, const void *b, size_t n) { return mem(pid, va, (void *)b, n, 1); }
#include "../src/main.h"
int tile_install(int p, const uint8_t *i, size_t n) { (void)p; (void)i; (void)n; return getenv("VF_TILE") ? atoi(getenv("VF_TILE")) : 0; }
int tile_clean(void) { plat_log("tile: old icons looked for"); return 0; }
int console_ok(char *o, size_t n) { const char *f = getenv("VF_FW"); snprintf(o, n, "%s", f ? f : "14.23"); double v = atof(o); return v < 1 || v >= 14.43 ? 0 : v >= 14 ? 1 : 2; }
