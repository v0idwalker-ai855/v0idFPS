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
void plat_freeze(int pid, int on) { kill(pid, on ? SIGSTOP : SIGCONT); }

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

int plat_procs(proc_t *out, int max) {
  static struct { int pid, tries; char tid[10]; } seen[1024];      /* do not ask twice about each process */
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
    if(!seen[i].tid[0] && seen[i].tries < 100) {
      app_info_t a; memset(&a, 0, sizeof(a)); seen[i].tries++;
      if(!sceKernelGetAppInfo(pid, &a)) {
        char t[32] = "";
        memcpy(t, a.title_id, 10);
        /* PS4 games may have no title there: ask which one is in front */
        if(!good_tid(t) && !strncmp(k->ki_comm, "eboot.bin", 9) && a.app_id && big_app && app_title && big_app() == (int)a.app_id) app_title((int)a.app_id, t);
        t[9] = 0;
        if(good_tid(t)) memcpy(seen[i].tid, t, 10);
      }
    }
    if(!strncmp(seen[i].tid, "CUSA", 4) || !strncmp(seen[i].tid, "PPSA", 4)) { out[n].pid = pid; memcpy(out[n++].tid, seen[i].tid, 10); }
  }
  /* forget the processes that ended, their numbers are used again */
  for(int i = 0; i < nseen;) if(!plat_alive(seen[i].pid)) seen[i] = seen[--nseen]; else i++;
  free(b);
  return n;
}

/* A game that ends still has a number for a while, but no list any more. */
static int ending(int pid) {
  int mib[4] = {CTL_KERN, KERN_PROC, KERN_PROC_PID, pid}; static uint8_t b[8192]; size_t sz = sizeof(b);
  if(sysctl(mib, 4, b, &sz, NULL, 0) || sz < offsetof(struct kinfo_proc, ki_comm)) return 0;      /* not known; there are other looks at it */
  const struct kinfo_proc *k = (const struct kinfo_proc *)b;
  return k->ki_pid == pid && k->ki_stat == SZOMB;
}
int plat_vmas(int pid, vma_t *out, int max);
static int look(uint64_t at, void *to, size_t n) { return kernel_copyout((intptr_t)at, to, n); }
static kmods_t mods[4];
/* What is known about its libraries, and if this one is not among them, looked up again, but not too often. Called with the lock. */
static kmods_t *mods_of(int pid, const char *want) {
  kmods_t *k = NULL, *old = &mods[0]; uint64_t now = plat_ms(), head; intptr_t p; int32_t is = 0; static uint64_t said;
  for(int i = 0; i < 4; i++) { if(mods[i].pid == pid) k = &mods[i]; if(mods[i].when < old->when) old = &mods[i]; }
  if(!k) { k = old; kmods_forget(k); k->pid = pid; k->first = now; }
  if((want && kmods_find(k, want)) || (k->when && now - k->when < (now - k->first < 8000 ? 40 : 500))) return k;
  k->when = now;
  if(ending(pid) || !(p = kernel_get_proc(pid)) || look((uint64_t)p + (uint64_t)KERNEL_OFFSET_PROC_P_PID, &is, 4) || is != pid || look((uint64_t)p + 0x3e8, &head, 8)) return k;
  if(kmods_walk(k, head, look) && !k->n && now - said > 5000) { said = now; plat_log("the libraries of process %d could not be listed", pid); }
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
  pthread_mutex_lock(&one); uint64_t a = kmods_symbol(mods_of(pid, lib), lib, nid, look); pthread_mutex_unlock(&one);
  return a;
}
int plat_vmas(int pid, vma_t *out, int max) {
  int mib[4] = {CTL_KERN, KERN_PROC, KERN_PROC_VMMAP, pid}, n = 0;
  size_t sz = 0; uint8_t *b, *p;
  if(sysctl(mib, 4, NULL, &sz, NULL, 0) || !sz || !(b = malloc(sz += sz / 4 + 4096))) return 0;
  if(sysctl(mib, 4, b, &sz, NULL, 0)) { free(b); return 0; }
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
static int put_in(int pid, const void *b, uint64_t va, size_t n) { pthread_mutex_lock(&one); int r = kernel_proc_copyin(pid, b, (intptr_t)va, n); pthread_mutex_unlock(&one); return r; }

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

int plat_write_code(int pid, uint64_t va, const void *b, size_t n) {
  uint8_t now[512];
  if(!plat_code_open(pid, va) || n > sizeof(now)) return -2;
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

int tile_install(int port, const uint8_t *icon, size_t icon_len) {
  char json[512], old[512], jp[96], ip[96]; struct stat st;
  int n = snprintf(json, sizeof(json), "{\n  \"applicationCategoryType\": 0,\n  \"titleId\": \"%s\",\n  \"deeplinkUri\": \"http://127.0.0.1:%d/?tile\",\n"
    "  \"localizedParameters\": {\n    \"defaultLanguage\": \"en-US\",\n    \"en-US\": {\n      \"titleName\": \"v0idFPS " VERSION "\"\n    }\n  }\n}\n", TILE_ID, port);
  snprintf(jp, sizeof(jp), "/user/app/%s/sce_sys/param.json", TILE_ID);
  snprintf(ip, sizeof(ip), "/user/app/%s/sce_sys/icon0.png", TILE_ID);
  FILE *f = fopen(jp, "rb"); int was = f != NULL;          /* an earlier version */
  if(f) {
    size_t r = fread(old, 1, sizeof(old), f); fclose(f);
    char meta[96]; snprintf(meta, sizeof(meta), "/user/appmeta/%s", TILE_ID);
    if(r == (size_t)n && !memcmp(old, json, r) && !stat(ip, &st) && (size_t)st.st_size == icon_len && !stat(meta, &st)) return 0;
  }
  mkdir("/user/app", 0755); mkdir("/user/app/" TILE_ID, 0755); mkdir("/user/app/" TILE_ID "/sce_sys", 0755);
  if(put(jp, json, (size_t)n) || put(ip, icon, icon_len)) { plat_log("tile: the files could not be written"); return -1; }


  void *h = lib("libSceAppInstUtil.sprx");
  if(!h) return -1;
  int (*init)(void) = (int (*)(void))sym(h, "sceAppInstUtilInitialize");
  int (*dir)(const char *, const char *, void *) = (int (*)(const char *, const char *, void *))sym(h, "sceAppInstUtilAppInstallTitleDir");
  int (*all)(void *) = (int (*)(void *))sym(h, "sceAppInstUtilAppInstallAll");
  if(!init || (!dir && !all)) { plat_log("tile: the installer lacks a function"); return -1; }
  int rc = init();
  plat_log("tile: installer ready (0x%08x)", rc);
  if(!rc) rc = dir ? dir(TILE_ID, "/user/app/", NULL) : all(NULL);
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
  static const char *const old[] = TILES_OLD; int n = 0, (*gone)(const char *) = NULL; struct stat st;
  int have = is_tile(TILE_ID), meta = !stat("/user/appmeta/" TILE_ID, &st), left = 0; for(size_t i = 0; i < sizeof(old) / sizeof(*old); i++) left += is_tile(old[i]);
  plat_log("tile: %d icons of earlier versions%s", left, left && (!have || !meta) ? ", they stay: the new one is not there yet" : "");
  if(!have || !meta) return 0;          /* the new one is not there: the old one is all there is */
  for(size_t i = 0; i < sizeof(old) / sizeof(*old); i++) if(strcmp(old[i], TILE_ID) && is_tile(old[i])) {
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
