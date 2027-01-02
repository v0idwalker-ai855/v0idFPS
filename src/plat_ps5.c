/* SPDX-License-Identifier: GPL-3.0-or-later
 * The console. The Media tile follows ViceTuner's vt_mediatile.c (GPL-3.0). */
#include <dlfcn.h>
#include <signal.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/sysctl.h>
#include <sys/types.h>
#include <sys/user.h>
#include <time.h>
#include <unistd.h>
#include <ps5/kernel.h>
#include <ps5/klog.h>
#include <ps5/mdbg.h>
#include <ps5/nid.h>
#include <pthread.h>
#include "main.h"
#include "plat.h"
#include "kmods.h"
#include "vrr.h"

typedef struct { char unused[45]; char message[3075]; } notify_t;
typedef struct { uint32_t app_id; uint64_t unk1; uint32_t type; char title_id[10]; char unk2[0x3c]; char room[256]; } app_info_t;
int sceKernelSendNotificationRequest(int, notify_t *, size_t, int);
int sceKernelGetAppInfo(pid_t, app_info_t *);
int sceKernelGetCpuTemperature(int *);
int sceUserServiceInitialize(void *);
int sceSystemServiceLaunchWebBrowser(const char *, void *);
int sceKernelGetSocSensorTemperature(int, int *);
/* Loaded while running, not at the start: a payload whose libraries do not load
 * ends without a word. */
static int (*big_app)(void);
static int (*app_title)(int, char *);

static FILE *lg;
static long lg_size; static int lg_new;
const char *plat_root(void) { return ""; }
uint64_t plat_ms(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (uint64_t)t.tv_sec * 1000 + (uint64_t)t.tv_nsec / 1000000; }

void plat_log(const char *f, ...) {
  char m[512]; va_list a; va_start(a, f); vsnprintf(m, sizeof(m), f, a); va_end(a);
  klog_printf("[v0idFPS] %s\n", m);
  if(!lg) { mkdir("/data/VoidFPS", 0777); rename("/data/VoidFPS/log.txt", "/data/VoidFPS/log.old.txt"); lg = fopen("/data/VoidFPS/log.txt", "w"); }
  if(lg && lg_size < 1 << 20) { lg_size += fprintf(lg, "[%8.2f] %s\n", (double)plat_ms() / 1000, m); fflush(lg); lg_new = 1; }
}
void plat_log_sync(void) { if(lg && lg_new) { lg_new = 0; fsync(fileno(lg)); } }

void plat_notify(const char *f, ...) {
  static notify_t r; va_list a; memset(&r, 0, sizeof(r));
  int n = snprintf(r.message, sizeof(r.message), "v0idFPS: ");
  va_start(a, f); vsnprintf(r.message + n, sizeof(r.message) - (size_t)n, f, a); va_end(a);
  sceKernelSendNotificationRequest(0, &r, sizeof(r), 0);
}

void plat_temps(int *a, int *b) {
  *a = *b = 0;
  if(sceKernelGetCpuTemperature(a) || *a < 5 || *a > 130) *a = -1;
  if(sceKernelGetSocSensorTemperature(0, b) || *b < 5 || *b > 130) *b = -1;
}
int plat_temp(void) { int a, b; plat_temps(&a, &b); return a > b ? a : b; }

void plat_banner(const char *text) {
  static notify_t r; memset(&r, 0, sizeof(r));
  snprintf(r.message, sizeof(r.message), "%s", text);
  sceKernelSendNotificationRequest(0, &r, sizeof(r), 0);
}

int plat_open_page(void) {
  static int once; char u[48];
  if(!once) { once = 1; sceUserServiceInitialize(0); }
  snprintf(u, sizeof(u), "http://127.0.0.1:%d/", PORT);
  return sceSystemServiceLaunchWebBrowser(u, 0);
}

int plat_alive(int pid) { return !kill(pid, 0); }

/* The SDK reaches into the system through one pipe, and finding a library of our
 * own goes through it as well. Two threads at once would read, or worse write,
 * where the other wanted to: only one at a time. */
static pthread_mutex_t one = PTHREAD_MUTEX_INITIALIZER;
static void *sym(void *h, const char *name) { pthread_mutex_lock(&one); void *p = dlsym(h, name); pthread_mutex_unlock(&one); return p; }
static void *lib(const char *name) {
  pthread_mutex_lock(&one); void *h = dlopen(name, RTLD_LAZY); pthread_mutex_unlock(&one);
  if(!h) plat_log("%s did not load", name);
  return h;
}

void plat_start(void) {
  lib("libSceIpmi.sprx"); lib("libSceUserService.sprx");       /* the others need these two */
  void *h = lib("libSceSystemService.sprx");
  if(h) { big_app = (int (*)(void))sym(h, "sceSystemServiceGetAppIdOfRunningBigApp"); app_title = (int (*)(int, char *))sym(h, "sceSystemServiceGetAppTitleId"); }
}

int plat_lang(void) {
  void *h = lib("libSceSystemService.sprx"); int32_t v = -1;
  int (*get)(int, int32_t *) = h ? (int (*)(int, int32_t *))sym(h, "sceSystemServiceParamGetInt") : NULL;
  return get && !get(1, &v) ? v : -1;
}

static int good_tid(const char *s) {
  for(int i = 0; i < 9; i++) if(i < 4 ? s[i] < 'A' || s[i] > 'Z' : s[i] < '0' || s[i] > '9') return 0;
  return !s[9];
}

static void mods_drop(int pid);
int plat_procs(proc_t *out, int max) {
  static struct { int pid, tries; char tid[10]; uint32_t run, app; uint64_t next; } seen[1024], last;      /* do not ask twice about each process */
  static int nseen;
  int mib[4] = {CTL_KERN, KERN_PROC, KERN_PROC_PROC, 0}, n = 0, me = getpid();
  size_t sz = 0; uint8_t *b, *p;
  if(sysctl(mib, 4, NULL, &sz, NULL, 0) || !(b = malloc(sz += sz / 4 + 4096))) return 0;
  if(sysctl(mib, 4, b, &sz, NULL, 0)) { free(b); return 0; }
  for(p = b; p < b + sz && n < max;) {
    struct kinfo_proc *k = (struct kinfo_proc *)p;
    if(k->ki_structsize <= 0) break;
    p += k->ki_structsize;
    int pid = k->ki_pid, i = 0;
    if(pid <= 0 || pid == me) continue;
    while(i < nseen && seen[i].pid != pid) i++;
    if(i == nseen) {
      if(nseen == 1024) nseen = i = 0;
      memset(&seen[i], 0, sizeof(seen[i])); seen[i].pid = pid; nseen++;
    }
    /* asked often at first, and then once a second: it may be given a title, or come to the front, long after its start */
    if(!seen[i].tid[0] && (seen[i].tries < 100 || (plat_game_file(k->ki_comm) && plat_ms() >= seen[i].next))) {
      app_info_t a; memset(&a, 0, sizeof(a)); seen[i].tries++; seen[i].next = plat_ms() + 1000;
      if(!sceKernelGetAppInfo(pid, &a)) {
        char t[32] = "";
        memcpy(t, a.title_id, 10); seen[i].app = (uint32_t)a.app_id;
        /* PS4 games may have no title there: ask which one is in front */
        /* a collection of games: its menu starts the game itself, a program of another name, and that one has no title either. It belongs to the same application */
        int kind = plat_game_file(k->ki_comm), gone = 1;
        for(int q = 0; q < nseen; q++) if(q != i && seen[q].tid[0] && seen[q].app == (uint32_t)a.app_id && plat_alive(seen[q].pid)) gone = 0;
        if(!good_tid(t) && a.app_id && (uint32_t)a.app_id == last.app && (kind == 1 || (kind == 2 && gone && big_app && big_app() == (int)a.app_id))) memcpy(t, last.tid, 10);
        if(!good_tid(t) && kind == 1 && a.app_id && big_app && app_title && big_app() == (int)a.app_id) app_title((int)a.app_id, t);
        t[9] = 0;
        if(good_tid(t)) { memcpy(seen[i].tid, t, 10); if(a.app_id && (t[0] == 'C' || t[0] == 'P')) { last.app = (uint32_t)a.app_id; memcpy(last.tid, t, 10); } if(strncmp(k->ki_comm, "eboot.bin", 9) && (t[0] == 'C' || t[0] == 'P')) plat_log("%s: its program %s, process %d", t, k->ki_comm, pid); }
      }
    }
    if(!strncmp(seen[i].tid, "CUSA", 4) || !strncmp(seen[i].tid, "PPSA", 4)) {
      uint32_t h = 5381; for(size_t c = 0; c < sizeof(k->ki_comm) && k->ki_comm[c]; c++) h = h * 33 + (uint8_t)k->ki_comm[c];
      if(seen[i].run && seen[i].run != h) { plat_log("process %d is %s now", pid, k->ki_comm); mods_drop(pid); }
      seen[i].run = h; out[n].pid = pid; out[n].run = h; memcpy(out[n++].tid, seen[i].tid, 10);
    }
  }
  /* forget the processes that ended, their numbers are used again */
  for(int i = 0; i < nseen;) if(!plat_alive(seen[i].pid)) seen[i] = seen[--nseen]; else i++;
  free(b);
  return n;
}

/* The server of ps5-force-120hz (dsancalm) and that of ps-patch-system (illusionyy) have the same name; the first gives a thread of its own a mark */
static int marked(int pid) {
  int mib[4] = {CTL_KERN, KERN_PROC, KERN_PROC_PID | KERN_PROC_INC_THREAD, pid}, yes = 0; size_t sz = 0; uint8_t *b;
  if(sysctl(mib, 4, NULL, &sz, NULL, 0) || !(b = malloc(sz += sz / 4 + 4096))) return 0;
  if(!sysctl(mib, 4, b, &sz, NULL, 0)) for(uint8_t *p = b; p + sizeof(struct kinfo_proc) <= b + sz;) {
    struct kinfo_proc *k = (struct kinfo_proc *)p; if(k->ki_structsize <= 0) break;
    yes |= !strncmp(k->ki_tdname, "120hz-force-srv", 16) || !strncmp(k->ki_tdname, "ps5120hz-srv", 16); p += k->ki_structsize;
  }
  free(b); return yes;
}
int plat_other_hz(void) {
  int mib[4] = {CTL_KERN, KERN_PROC, KERN_PROC_PROC, 0}, server = 0, web = 0, watcher = 0; size_t sz = 0; uint8_t *b; static int was, what;
  if(sysctl(mib, 4, NULL, &sz, NULL, 0) || !(b = malloc(sz += sz / 4 + 4096))) return 0;
  if(!sysctl(mib, 4, b, &sz, NULL, 0)) for(uint8_t *p = b; p + sizeof(struct kinfo_proc) <= b + sz;) {
    struct kinfo_proc *k = (struct kinfo_proc *)p; if(k->ki_structsize <= 0) break;
    if(!strncmp(k->ki_comm, "patch-server.elf", 16)) server = k->ki_pid;
    web |= !strncmp(k->ki_comm, "patch-web.elf", 13); watcher |= !strncmp(k->ki_comm, "120hz-force", 11); p += k->ki_structsize;
  }
  free(b);
  if(!server) { was = 0; return web ? 2 : 0; }
  if(server != was || what == 3) { was = server; what = watcher || marked(server) ? 1 : web ? 2 : 3; }
  return what;
}
int plat_app_words(int pid, uint32_t *out, int n) {
  union { app_info_t a; uint32_t w[256]; } u; memset(&u, 0, sizeof(u));
  if(n > 256 || sceKernelGetAppInfo(pid, &u.a)) return 0;
  memcpy(out, u.w, (size_t)n * 4); return n;
}

/* What the system says about it: 1 = it is ending. Such a game still has a number for a while, but no list any more, and its memory goes back to the
 * system piece by piece. 2 = stopped. -1 = not known */
static int status(int pid) {
  int mib[4] = {CTL_KERN, KERN_PROC, KERN_PROC_PID, pid}; uint8_t b[8192] __attribute__((aligned(8))); size_t sz = sizeof(b);
  if(sysctl(mib, 4, b, &sz, NULL, 0) || sz < offsetof(struct kinfo_proc, ki_comm)) return -1;
  const struct kinfo_proc *k = (const struct kinfo_proc *)b;
  return k->ki_pid != pid ? -1 : k->ki_stat == SZOMB || k->ki_flag & P_WEXIT ? 1 : k->ki_stat == SSTOP ? 2 : 0;
}
static int ending(int pid) { return status(pid) == 1; }        /* not known: there are other looks at it */
int plat_held(int pid) { int s = status(pid); return s < 0 || s == 1 ? -1 : s == 2; }        /* one that is ending is not there any more */
int plat_vmas(int pid, vma_t *out, int max);
static int look(uint64_t at, void *to, size_t n) { return kernel_copyout((intptr_t)at, to, n); }
static kmods_t mods[4];
/* The same for its list of libraries: a game that is closed takes that list with it while it is read, and what lies there afterwards may be anything.
 * So it is asked before each piece whether the game is still there. */
static int look_pid;
static int look_alive(uint64_t at, void *to, size_t n) { return status(look_pid) == 1 || status(look_pid) < 0 ? -1 : look(at, to, n); }
static void mods_drop(int pid) { pthread_mutex_lock(&one); for(int i = 0; i < 4; i++) if(mods[i].pid == pid) kmods_forget(&mods[i]); pthread_mutex_unlock(&one); }      /* another program runs in that process now */
/* What is known about its libraries, and if this one is not among them, looked up again, but not too often. Called with the lock. */
static kmods_t *mods_of(int pid, const char *want) {
  kmods_t *k = NULL, *old = &mods[0]; uint64_t now = plat_ms(), head; intptr_t p; int32_t is = 0; static uint64_t said;
  for(int i = 0; i < 4; i++) { if(mods[i].pid == pid) k = &mods[i]; if(mods[i].when < old->when) old = &mods[i]; }
  if(!k) { k = old; kmods_forget(k); k->pid = pid; k->first = now; }
  if((want && kmods_find(k, want)) || (k->when && now - k->when < (now - k->first < 8000 && (!want || !strcmp(want, "eboot.bin") || !strcmp(want, "libSceVideoOut.sprx") || !strcmp(want, "libkernel.sprx")) ? 40 : 500))) return k;          /* each look at the list while the game changes it is a risk: often only for what the first moments are about */
  k->when = now;
  /* it stands still meanwhile, so that it neither loads nor lets go of one. If it does not stop, it is on its way in or out: another time */
  if(status(pid) != 0 && status(pid) != 2) return k;
  plat_freeze(pid, 1);
  if(plat_held(pid) == 1 && (p = kernel_get_proc(pid)) && !look((uint64_t)p + (uint64_t)KERNEL_OFFSET_PROC_P_PID, &is, 4) && is == pid && !ending(pid) && !look((uint64_t)p + 0x3e8, &head, 8)) {
    look_pid = pid;
    if(kmods_walk(k, head, look_alive) && !k->n && now - said > 5000) { said = now; plat_log("the libraries of process %d could not be listed", pid); }
  }
  plat_freeze(pid, 0);
  return k;
}
/* The end of a module, for one built for a fixed place looked up once. Called with the lock. */
static uint64_t top_of(int pid, const kmod_t *m) {
  static vma_t v[4096]; static uint64_t ends[4096], top, size; static int who, tries; int n = 0;
  if(m->base) return kmods_top(m, NULL, 0);
  if(who != pid || size != m->size) { who = pid; size = m->size; top = 0; tries = 0; }
  if(top || tries >= 20) return top;
  tries++; int k = plat_vmas(pid, v, 4096); for(int i = 0; i < k; i++) if(v[i].prot & P_W && !(v[i].prot & P_X)) ends[n++] = v[i].end;
  return top = kmods_top(m, ends, n);
}
uint64_t plat_module(int pid, const char *name) {
  static int said; uint64_t b, top = 0, size = 0; int new_;
  pthread_mutex_lock(&one); const kmod_t *m = kmods_find(mods_of(pid, name), name); b = m ? kmods_base(m) : 0; new_ = b && !m->base && said != pid; if(new_) { said = pid; size = m->size; top = top_of(pid, m); } pthread_mutex_unlock(&one);
  if(new_) plat_log("process %d is built for one fixed place: size 0x%llx, ends at 0x%llx%s", pid, (unsigned long long)size, (unsigned long long)top, top ? "" : " (not certain yet)");
  return b;
}
int plat_in_module(int pid, uint64_t base, uint64_t va) {
  int yes = 0;
  pthread_mutex_lock(&one); const kmods_t *k = mods_of(pid, "eboot.bin");
  for(int i = 0; i < k->n; i++) { uint64_t from = kmods_base(&k->m[i]); if(from && va >= from && va <= top_of(pid, &k->m[i])) { yes = from == base; break; } }
  pthread_mutex_unlock(&one); return yes;
}
uint64_t plat_top(int pid, uint64_t base) {
  uint64_t top = 0;
  pthread_mutex_lock(&one); const kmods_t *k = mods_of(pid, "eboot.bin");
  for(int i = 0; i < k->n && !top; i++) if(kmods_base(&k->m[i]) == base) top = top_of(pid, &k->m[i]);
  pthread_mutex_unlock(&one); return top;
}
uint64_t plat_symbol(int pid, const char *lib, const char *sym) {
  char nid[12]; nid_encode(sym, nid);
  pthread_mutex_lock(&one); uint64_t a = 0; kmods_t *k = mods_of(pid, lib); look_pid = pid; a = kmods_symbol(k, lib, nid, look_alive); pthread_mutex_unlock(&one);
  return a;
}
int plat_vmas(int pid, vma_t *out, int max) {
  int mib[4] = {CTL_KERN, KERN_PROC, KERN_PROC_VMMAP, pid}, n = 0;
  size_t sz = 0; uint8_t *b = NULL, *p; static size_t enough = 256 * 1024; uint64_t at = plat_ms();
  /* asking how much room the answer needs takes as long as the answer: tried with what was enough before */
  if((b = malloc(sz = enough)) && sysctl(mib, 4, b, &sz, NULL, 0)) { free(b); b = NULL; }
  if(!b) {
    if(sysctl(mib, 4, NULL, &sz, NULL, 0) || !sz || !(b = malloc(sz += sz / 4 + 4096))) return 0;
    size_t had = sz; if(sysctl(mib, 4, b, &sz, NULL, 0)) { free(b); return 0; }
    if(had > enough && had < 8u << 20) enough = had;
  }
#ifdef LAB
  static uint64_t worst; at = plat_ms() - at; if(at > worst + 10) { worst = at; plat_log("lab: what memory process %d has took %llu ms to ask", pid, (unsigned long long)at); }
#else
  (void)at;
#endif
  for(p = b; p + offsetof(struct kinfo_vmentry, kve_path) <= b + sz && n < max;) {
    struct kinfo_vmentry *k = (struct kinfo_vmentry *)p;
    if(k->kve_structsize <= 0) break;
    p += k->kve_structsize;
    if(k->kve_end <= k->kve_start) continue;
    out[n].start = k->kve_start; out[n].end = k->kve_end;
    out[n++].prot = (k->kve_protection & KVME_PROT_READ ? P_R : 0) | (k->kve_protection & KVME_PROT_WRITE ? P_W : 0) | (k->kve_protection & KVME_PROT_EXEC ? P_X : 0);
  }
  free(b);
  return n;
}

/* Only through the debug interface, which answers "no" (or zeros) for memory
 * that may not be read. The kernel's direct map would panic there. */
int plat_read(int pid, uint64_t va, void *b, size_t n) { pthread_mutex_lock(&one); int r = mdbg_copyout(pid, (intptr_t)va, b, n); pthread_mutex_unlock(&one); return r ? -1 : 0; }
/* Writing. Where the debug interface does not write (newer systems) the SDK looks up which piece of the console's memory lies behind the address and
 * writes there, without asking anybody: if the game is ending, or the number belongs to another program by now, that piece may already be the
 * system's own, and the console goes off. The same way here, but only if the game is there and not ending, and only where that piece holds just
 * what the debug interface reads at the address. */
extern unsigned long KERNEL_ADDRESS_DMAP_BASE; int kernel_proc_getpaddr(int, unsigned long, unsigned long *, unsigned long *);
static int same_one(int pid) {              /* the SDK remembers where it found a number, for ever */
  intptr_t p = kernel_get_proc(pid); int32_t is = 0;
  return p && kmods_kernel((uint64_t)p, 4096) && !look((uint64_t)p + (uint64_t)KERNEL_OFFSET_PROC_P_PID, &is, 4) && is == pid;
}
static int w_ok(int pid) { return status(pid) != 1 && same_one(pid); }
static int w_get(int pid, uint64_t va, void *to, size_t n) { return mdbg_copyout(pid, (intptr_t)va, to, n); }
static int w_put(int pid, uint64_t va, const void *b, size_t n) { return mdbg_copyin(pid, b, (intptr_t)va, n); }
static int w_where(int pid, uint64_t va, uint64_t *at, size_t *len) { unsigned long pa = 0, l = 0; if(kernel_proc_getpaddr(pid, va, &pa, &l)) return -1; *at = KERNEL_ADDRESS_DMAP_BASE + pa; *len = l; return 0; }
static int w_kput(uint64_t at, const void *b, size_t n) { return kernel_copyin(b, (intptr_t)at, n); }
static const kput_t writes = {w_ok, w_get, w_put, w_where, look, w_kput};
static int put_in(int pid, const void *b, uint64_t va, size_t n) {
  pthread_mutex_lock(&one); int r = kput(&writes, pid, b, va, n); pthread_mutex_unlock(&one);
  if(r == KPUT_OTHER) plat_log("process %d: what lies behind 0x%llx is not what the game has there, not written", pid, (unsigned long long)va);
  return r;
}

static int prot_at(int pid, uint64_t va, size_t n, uint64_t *start) {
  static vma_t v[4096];
  int k = plat_vmas(pid, v, 4096);
  for(int i = 0; i < k; i++) if(va >= v[i].start && va + n <= v[i].end) { *start = v[i].start; return v[i].prot; }
  return 0;
}

int plat_code_open(int pid, uint64_t va) {
  static uint8_t b[4096]; uint64_t s; int zero = 1;
  /* native code is often marked execute-only and still readable in copies that
   * are not protected: only trying tells */
  if(!(prot_at(pid, va, 1, &s) & P_X)) return 0;
  if(plat_read(pid, s, b, sizeof(b))) return 0;
  for(size_t i = 0; i < sizeof(b); i++) zero &= !b[i];
  return !zero;                              /* protected code fails or reads as zeros */
}

/* What a game may do stands beside its name in what the system keeps about its process; a game whose file does not say 120 Hz is refused them for
 * that. That it is this word, and these two bits, is from ps5-force-120hz (dsancalm) and ps-patch-system (illusionyy), which change it earlier, in the
 * system's shell. Written only if the system's own answer about this game is found there word for word, in one place, and nothing but that word. */
#define PROC_SURE 0x580                   /* kstuff uses a word up to there, so that much of it is there */
#define PROC_MOST 0x1800                  /* and more is only read as far as the same page goes */
#define MAY 19
#define MAY_BITS 0x40040u                 /* 120 Hz; a changing refresh rate */
static int there(int pid) { int s = status(pid); return s == 0 || s == 2; }        /* known to be, and not ending */
static int allow_120(int pid, const char *tid) {          /* with the lock: the system is read and written through one pipe */
  static uint32_t b[PROC_MOST / 4]; uint32_t w[24]; intptr_t p; int hit = -1, hits = 0, names = 0, name = -1;
  if(plat_app_words(pid, w, 24) != 24 || memcmp(&w[4], tid, 9)) { plat_log("%s: 120 Hz cannot be allowed: the system says nothing about it", tid); return 0; }
  if((w[MAY] & (g_vrr ? MAY_BITS : 0x40)) == (g_vrr ? MAY_BITS : 0x40)) return 1;
  if(!there(pid) || !same_one(pid) || !(p = kernel_get_proc(pid)) || (p & 7)) { plat_log("%s: 120 Hz cannot be allowed: its process cannot be found", tid); return 0; }
  size_t len = 0x4000 - ((uint64_t)p & 0x3fff); if(len < PROC_SURE) len = PROC_SURE; if(len > PROC_MOST) len = PROC_MOST;
  int n = (int)(len / 4);
  if(!kmods_kernel((uint64_t)p, len) || look((uint64_t)p, b, len)) { plat_log("%s: 120 Hz cannot be allowed: its process cannot be read", tid); return 0; }
  for(int i = 0; i + 3 <= n; i++) if(!memcmp((const char *)&b[i], tid, 9)) { names++; if(name < 0) name = i; }
  for(int i = 0; i + 8 <= n; i++) if(!memcmp(&b[i], &w[MAY - 7], 32)) { hit = i + 7; hits++; }
  int fits = hits == 1 && names == 1 && hit == name + MAY - 4;
  plat_log("%s: its process, %d bytes looked at: its name %d times, first at +0x%x, the words %d times, at +0x%x", tid, (int)len, names, name < 0 ? 0 : (unsigned)name * 4, hits, hit < 0 ? 0 : (unsigned)hit * 4);
#ifdef LAB
  char m[420]; int k = 0;
  for(int i = name < 4 ? n : name - 4, e = i + 64 < n ? i + 64 : n, c = 0; i < e; i++) { k += snprintf(m + k, sizeof(m) - (size_t)k, " %x", b[i]); if(++c % 32 == 0 || i == e - 1) { plat_log("  up to %x:%s", (unsigned)(i + 1) * 4, m); k = 0; } }
#endif
  if(!fits) { plat_log("%s: 120 Hz not allowed, nothing changed: it is not kept there as the system tells it", tid); return 0; }
  uint32_t v = b[hit] | MAY_BITS, now[MAY - 3]; uint64_t to = (uint64_t)p + (uint64_t)hit * 4;          /* from its name to that word */
  plat_log("%s: next: the system keeps 0x%x about it at +0x%x, that becomes 0x%x", tid, b[hit], (unsigned)hit * 4, v); plat_log_sync();
  /* writing that to the disk took its time: all of it once more, right before */
  if(look((uint64_t)p + (uint64_t)name * 4, now, sizeof(now)) || memcmp(now, &b[name], sizeof(now)) || kernel_get_proc(pid) != p || !same_one(pid) || !there(pid)) { plat_log("%s: it changed meanwhile, left alone", tid); return 0; }
  if(kernel_copyin(&v, (intptr_t)to, 4) || plat_app_words(pid, w, 24) != 24) { plat_log("%s: it could not be written", tid); return 0; }
  plat_log("%s: the system says 0x%x about it now", tid, w[MAY]); return (w[MAY] & 0x40) != 0;
}
/* The system's shell. Only where vrr.c asks for it */
int plat_shell(uint64_t *base, uint64_t *size) {
  int mib[4] = {CTL_KERN, KERN_PROC, KERN_PROC_PROC, 0}, pid = 0, many = 0; size_t sz = 0; uint8_t *b, *p;
  if(sysctl(mib, 4, NULL, &sz, NULL, 0) || !(b = malloc(sz += sz / 4 + 4096))) return 0;
  if(!sysctl(mib, 4, b, &sz, NULL, 0)) for(p = b; p < b + sz;) { struct kinfo_proc *k = (struct kinfo_proc *)p; if(k->ki_structsize <= 0) break; p += k->ki_structsize; if(!strcmp(k->ki_comm, "SceShellCore")) { pid = k->ki_pid; many++; } }
  free(b); if(many != 1) return 0;
pthread_mutex_lock(&one); uint64_t at = (uint64_t)kernel_dynlib_mapbase_addr(pid, 0); pthread_mutex_unlock(&one);
  if(!at || (at & 0x3fff)) return 0;
  *base = at; *size = 256ull << 20; return pid;          /* its code is the first piece from there on, vrr.c asks the list of its memory */
}
int plat_shell_open(int pid, uint64_t from, uint64_t n) { pthread_mutex_lock(&one); int r = kernel_mprotect(pid, (intptr_t)from, n, 1 | 4); pthread_mutex_unlock(&one); return r; }
uint32_t plat_fw(void) { return kernel_get_fw_version(); }
int plat_allow_120(int pid, const char *tid) { pthread_mutex_lock(&one); int r = allow_120(pid, tid); pthread_mutex_unlock(&one); return r; }
int plat_write_code(int pid, uint64_t va, const void *b, size_t n) {
  uint8_t now[512]; static uint8_t page[0x4000]; uint64_t s = 0, at = va & ~0x3fffull; int zero = 1;
  if(!plat_code_open(pid, va) || n > sizeof(now)) return -2;
  /* its beginning can be read, and here? A page that is all zeros is not free room, it is one that says no */
  prot_at(pid, va, n, &s); if(at < s) at = s;
  if(plat_read(pid, at, page, sizeof(page) - (size_t)(at & 0x3fff))) return -2;
  for(size_t i = 0; i < sizeof(page) - (size_t)(at & 0x3fff) && zero; i++) zero = !page[i];
  if(zero) return -2;
  return put_in(pid, b, va, n) || plat_read(pid, va, now, n) || memcmp(now, b, n) ? -1 : 0;
}

int plat_make_code(int pid, uint64_t va, size_t len) { pthread_mutex_lock(&one); int r = kernel_mprotect(pid, (intptr_t)va, len, 1 | 4); pthread_mutex_unlock(&one); return r ? -1 : 0; }

int plat_write_data(int pid, uint64_t va, const void *b, size_t n) {
  uint64_t s; int p = prot_at(pid, va, n, &s);
  if(!(p & P_R) || (p & P_X)) return -2;
  return put_in(pid, b, va, n) ? -1 : 0;
}

static int put(const char *path, const void *b, size_t n) {
  FILE *f = fopen(path, "wb");
  if(!f) return -1;
  size_t w = fwrite(b, 1, n, f);
  return fclose(f) || w != n ? -1 : 0;
}

static const char *tile_id(void) { return g_media ? TILE_MEDIA : TILE_GAMES; }
int tile_install(int port, const uint8_t *icon, size_t icon_len) {
  char json[512], old[512], jp[96], ip[96], bp[64], dp[80]; struct stat st; const char *const id = tile_id(); int media = g_media;
  snprintf(bp, sizeof(bp), "/user/app/%s", id); snprintf(dp, sizeof(dp), "%s/sce_sys", bp);
  int n = snprintf(json, sizeof(json), "{\n  \"applicationCategoryType\": %d,\n  \"titleId\": \"%s\",\n  \"deeplinkUri\": \"http://127.0.0.1:%d/?tile\",\n"
    "  \"localizedParameters\": {\n    \"defaultLanguage\": \"en-US\",\n    \"en-US\": {\n      \"titleName\": \"v0idFPS " VERSION "\"\n    }\n  }\n}\n", media ? 65536 : 0, id, port);
  snprintf(jp, sizeof(jp), "/user/app/%s/sce_sys/param.json", id);
  snprintf(ip, sizeof(ip), "/user/app/%s/sce_sys/icon0.png", id);
  FILE *f = fopen(jp, "rb"); int was = f != NULL;          /* an earlier version */
  if(f) {
    size_t r = fread(old, 1, sizeof(old), f); fclose(f);
    char meta[96]; snprintf(meta, sizeof(meta), "/user/appmeta/%s", id);
    if(r == (size_t)n && !memcmp(old, json, r) && !stat(ip, &st) && (size_t)st.st_size == icon_len && !stat(meta, &st)) return 0;
  }
  mkdir("/user/app", 0755); mkdir(bp, 0755); mkdir(dp, 0755);
  if(put(jp, json, (size_t)n) || put(ip, icon, icon_len)) { plat_log("tile: the files could not be written"); return -1; }


  void *h = lib("libSceAppInstUtil.sprx");
  if(!h) return -1;
  int (*init)(void) = (int (*)(void))sym(h, "sceAppInstUtilInitialize");
  int (*dir)(const char *, const char *, void *) = (int (*)(const char *, const char *, void *))sym(h, "sceAppInstUtilAppInstallTitleDir");
  int (*all)(void *) = (int (*)(void *))sym(h, "sceAppInstUtilAppInstallAll");
  if(!init || (!dir && !all)) { plat_log("tile: the installer lacks a function"); return -1; }
  int rc = init();
  plat_log("tile: installer ready (0x%08x)", rc);
  if(!rc) rc = dir ? dir(id, "/user/app/", NULL) : all(NULL);
  plat_log("tile: installed (0x%08x)", rc);
  return rc ? -1 : was ? 2 : 1;
}

/* The icon of an earlier version. Only one of our own numbers, only if what lies there says that it is v0idFPS and has our page behind it, and only
 * once the new one is in its place. The console takes it away itself; nothing is deleted by hand. */
static int is_tile(const char *id) {
  char p[96], b[600]; snprintf(p, sizeof(p), "/user/app/%s/sce_sys/param.json", id);
  FILE *f = fopen(p, "rb"); if(!f) return 0;
  size_t n = fread(b, 1, sizeof(b) - 1, f); fclose(f); b[n] = 0;
  return strstr(b, id) && strstr(b, "\"titleName\": \"v0idFPS ") && strstr(b, "/?tile\"");
}
int tile_clean(void) {
  const char *const id = tile_id(); char ap[64]; snprintf(ap, sizeof(ap), "/user/appmeta/%s", id);
  static const char *const old[] = TILES_OLD; int n = 0, (*gone)(const char *) = NULL; struct stat st;
  int have = is_tile(id), meta = !stat(ap, &st), left = 0; for(size_t i = 0; i < sizeof(old) / sizeof(*old); i++) left += strcmp(old[i], id) && is_tile(old[i]);
  plat_log("tile: %d icons of earlier versions%s", left, left && (!have || !meta) ? ", they stay: the new one is not there yet" : "");
  if(!have || !meta) return 0;          /* the new one is not there: the old one is all there is */
  for(size_t i = 0; i < sizeof(old) / sizeof(*old); i++) if(strcmp(old[i], id) && is_tile(old[i])) {
    if(!gone) {
      void *h = lib("libSceAppInstUtil.sprx"); int (*init)(void) = h ? (int (*)(void))sym(h, "sceAppInstUtilInitialize") : NULL;
      gone = h ? (int (*)(const char *))sym(h, "sceAppInstUtilAppUnInstall") : NULL;
      if(!init || !gone) { plat_log("tile: the old icon stays, the installer lacks a function"); return n; }
      init();
    }
    plat_log("tile: taking away the old icon %s", old[i]); plat_log_sync();
    int rc = gone(old[i]); plat_log("tile: old icon %s: 0x%08x%s", old[i], rc, rc ? ", it stays. Delete it with the Options button" : ""); n += !rc;
  }
  return n;
}

/* 1.00 to 14.42, what the SDK knows the inside of: 1 = tried on a console, 2 = nobody has yet, 0 = no.
 * Nothing here depends on the version itself: every function is asked for by name and
 * every place is looked at before it is written to */
int console_ok(char *out, size_t n) {
  uint32_t v = kernel_get_fw_version();
  snprintf(out, n, "%x.%02x", v >> 24, v >> 16 & 0xff);
  return v < 0x01000000 || v >= 0x14430000 ? 0 : v >= 0x14000000 ? 1 : 2;
}
