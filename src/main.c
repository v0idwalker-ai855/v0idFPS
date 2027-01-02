/* SPDX-License-Identifier: GPL-3.0-or-later
 * v0idFPS, by v0idwalker-ai855: start-up, and the page behind its icon. */
#include <arpa/inet.h>
#include <netinet/in.h>
#include <poll.h>
#include <errno.h>
#include <pthread.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <unistd.h>
#include "vrr.h"
#include "game.h"
#include "sum.h"
#include "lang.h"
#include "main.h"
#include "update.h"
#include "boot.h"
#include "bar.h"

static volatile int quit;
static char fw[16];
typedef struct { char *p; size_t n, cap; } str_t;

static void add(str_t *s, const char *f, ...) {
  va_list a; va_start(a, f);
  if(s->cap - s->n < 1024) { char *q = realloc(s->p, s->cap = s->cap * 2 + 8192); if(!q) abort(); s->p = q; }
  int k = vsnprintf(s->p + s->n, s->cap - s->n, f, a); va_end(a);
  if(k > 0) s->n += (size_t)k < s->cap - s->n ? (size_t)k : s->cap - s->n - 1;
}
static void add_str(str_t *s, const char *t) {
  char b[512]; size_t n = 0;                     /* names and versions are shorter than 100 */
  b[n++] = '"';
  for(; *t && n < sizeof(b) - 4; t++) { unsigned char c = (unsigned char)*t; if(c == '"' || c == '\\') b[n++] = '\\'; b[n++] = c < 32 ? ' ' : (char)c; }
  b[n++] = '"'; b[n] = 0; add(s, "%s", b);
}

static void send_all(int fd, const void *b, size_t n) {
  const char *p = b;
  uint64_t from = plat_ms();
  while(n) { ssize_t k = send(fd, p, n, 0); if(k < 0 && errno == EINTR) continue; if(k <= 0 || plat_ms() - from > 60000) return; p += k; n -= (size_t)k; }
}
static void reply_as(int fd, int code, const char *type, const void *b, size_t n, const char *keep) {
  char h[256];
  int k = snprintf(h, sizeof(h), "HTTP/1.1 %d %s\r\nContent-Type: %s\r\nContent-Length: %zu\r\nCache-Control: %s\r\nConnection: close\r\n\r\n", code, code == 200 ? "OK" : "Error", type, n, keep);
  send_all(fd, h, (size_t)k); send_all(fd, b, n);
}
static void reply(int fd, int code, const char *type, const void *b, size_t n) { reply_as(fd, code, type, b, n, "no-store"); }

/* What the browser keeps, so that the app opens without us: before the file was sent, or without homebrew at all. Else the console shows that there is
 * no connection, and goes on showing it. Another number in here, and the browser fetches all of it again. */
static void manifest(int fd) {
  char m[256]; uint32_t h = 2166136261u; int n; for(size_t i = 0; i < ui_html_len; i++) h = (h ^ ui_html[i]) * 16777619u;
  n = snprintf(m, sizeof(m), "CACHE MANIFEST\n# v0idFPS %s %08x\nCACHE:\n/\n/?tile\n/icon.png\n\nNETWORK:\n*\n", VERSION, h);
  reply_as(fd, 200, "text/cache-manifest", m, (size_t)n, "no-cache");
}

/* The console's address in the network, for the QR code. Nothing is sent to find it out */
static const char *own_ip(void) {
  static char ip[INET_ADDRSTRLEN]; static uint64_t when;          /* with the lock held; it hardly ever changes */
  if(when && plat_ms() - when < 10000) return ip;
  when = plat_ms(); struct sockaddr_in a = {0}; socklen_t n = sizeof(a); int s = socket(AF_INET, SOCK_DGRAM, 0); ip[0] = 0;
  a.sin_family = AF_INET; a.sin_port = htons(53); a.sin_addr.s_addr = htonl(0x08080808);
  if(s >= 0 && !connect(s, (struct sockaddr *)&a, sizeof(a)) && !getsockname(s, (struct sockaddr *)&a, &n)) inet_ntop(AF_INET, &a.sin_addr, ip, sizeof(ip));
  if(s >= 0) close(s);
  return ip;
}

/* While a game is searched the lock may be held for seconds. Whoever only looks gets what was last known then, and the page goes on answering */
static pthread_mutex_t kept_lock = PTHREAD_MUTEX_INITIALIZER; static str_t kept;
static void state_json(int fd, int fresh) {
  str_t s = {0}; int have = fresh ? (app_lock(), 1) : 0;
  for(int i = 0; !have && i < 25; i++) if(!(have = app_trylock())) usleep(20000);
  if(!have) {
    pthread_mutex_lock(&kept_lock); if(kept.n && (s.p = malloc(kept.n))) memcpy(s.p, kept.p, s.n = kept.n);
    pthread_mutex_unlock(&kept_lock);
    if(s.n) { reply(fd, 200, "application/json; charset=utf-8", s.p, s.n); free(s.p); return; }
    app_lock();
  }
  add(&s, "{\"version\":\"%s\",\"fw\":\"%s\",\"active\":%d,\"autostart\":%d,\"boot\":%d,\"bootst\":%d,\"notices\":%d,\"hz\":%d,\"loose\":%d,\"vrr\":%d,\"vrrst\":%d,\"media\":%d,\"ui\":%d,\"hztv\":%d,\"f120\":%d,\"temp\":%d,\"hot\":%d,\"lang\":\"%s\",\"sys\":\"%s\",\"bar\":{\"on\":%d,\"temp\":%d,\"pos\":%d,\"color\":%d,\"size\":%d,\"back\":%d,\"fps\":%d,\"fcolor\":%d,\"fsize\":%d,\"st\":%d,\"menu\":%d,\"combo\":%u},\"games\":[", VERSION, fw, g_active, g_autostart, g_boot, g_boot_state, g_notices, g_hz, g_loose, g_vrr, g_vrr_state, g_media, g_ui, g_hz_tv, g_other_hz, g_temp, g_hot, g_lang, lang_system(), g_bar.on, g_bar.temp, g_bar.pos, g_bar.color, g_bar.size, g_bar.back, g_bar.fps, g_bar.fcolor, g_bar.fsize, g_bar_state, g_menu, g_combo);
  for(int i = 0; i < ngames; i++) {
    game_t *g = &games[i];
    add(&s, "%s{\"id\":\"%s\",\"name\":", i ? "," : "", g->tid); add_str(&s, g->name);
    add(&s, ",\"ver\":"); add_str(&s, g->ver);
    add(&s, ",\"on\":%d,\"live\":%d,\"hz120\":%d,\"bad\":%d,\"engine\":%d,\"state\":%d,\"hz\":%d,\"hzo\":%d,\"hzl\":%d,\"hzw\":%d,\"hza\":\"0x%x\",\"hfr\":%d,\"smooth\":%d,\"sm\":%d,\"smhz\":%d,\"fps\":%d,\"nofps\":%d,\"own\":%d,\"met\":%d,\"gfx\":%d,\"res\":%d,\"rs\":%d,\"gcan\":%d,\"sh\":%d,\"gs\":%d,\"fg\":%d,\"fgs\":%d,\"gen\":%d,\"fgx\":%d,\"slow\":%d,\"fix\":%d,\"tempo\":%d,\"pst\":%d,\"pt\":%d,\"ptv\":\"%s\",\"running\":%d,\"last\":%d,\"usual\":%d,\"icon\":%d}",
        game_on(g), g->live, game_hz(g), g->bad, g->engine, g->state, g->hz_state, g->hz_out, g->hz_level, g->hz_why, g->hz_raw, g->hz_may, g->smooth != 2, g->sm_state, g->sm_hz, g->fps, g->nofps, g->own_limit, g->met, g->gfx, g->res ? g->res : 100, g->res_state, g->gfx_can, g->sharp, g->gfx_state, g->fg, g->fgs, g->gen, g->fgx, g->guard ? 0 : g->slow, g->fixed, g->tempo, g->tempo_st, g->patch, g->patch_ver, g->running, g->last, g->usual, !!g->icon[0]);
  }
  add(&s, "],\"ip\":\"%s\"}", own_ip());
  app_unlock();
  reply(fd, 200, "application/json; charset=utf-8", s.p, s.n);
  pthread_mutex_lock(&kept_lock); str_t was = kept; kept = s; pthread_mutex_unlock(&kept_lock); free(was.p);
}

static int arg(const char *url, const char *key, char *out, size_t n) {
  const char *p = strchr(url, '?'); size_t k = strlen(key);
  while(p) { p++; if(!strncmp(p, key, k) && p[k] == '=') { size_t i = 0; for(p += k + 1; *p && *p != '&' && i + 1 < n; p++) out[i++] = *p; out[i] = 0; return 1; } p = strchr(p, '&'); }
  return 0;
}

static void set(const char *url) {
  char k[16] = "", v[16] = "", t[16] = "";
  arg(url, "k", k, sizeof(k)); arg(url, "v", v, sizeof(v)); arg(url, "t", t, sizeof(t));
  int n = atoi(v), save = 1;
  app_lock();
  game_t *g = t[0] ? game_get(t, 0) : NULL;
  if(!strcmp(k, "open")) { if(!g_open) { g_active = g_all; plat_log("opened, %s", g_all ? "on" : "all games are off, as they were left"); if(g_all) plat_say("%s \xe2\x9c\x93", say()->all); } g_open = 1; }
  else if(!strcmp(k, "active")) {               /* the big switch moves all others */
    g_open = 1; g_all = g_active = !!n; plat_log("all games %s", n ? "on" : "off");
    for(int i = 0; i < ngames; i++) games[i].mode = MODE_AUTO;
  }
  else if(g && !strcmp(k, "on")) { g_open = 1; g->mode = !!n == g_active ? MODE_AUTO : n ? MODE_ON : MODE_OFF; if(n) { g->ran |= g->slow; g->bad = g->slow = g->stuck = g->hzbad = 0; } plat_log("%s: %s", g->tid, n ? "on" : "off"); }
  else if(!strcmp(k, "lang")) { snprintf(g_lang, sizeof(g_lang), "%s", v); if(strcmp(say()->code, g_lang)) g_lang[0] = 0; }          /* "auto" too */
  else if(!strcmp(k, "autostart")) g_autostart = !!n;
  else if(!strcmp(k, "boot")) { g_boot = !!n; plat_log("start by itself %s", n ? "wanted" : "not wanted"); boot_check(1); }
  else if(!strcmp(k, "notices")) g_notices = !!n;
  else if(!strcmp(k, "bar")) { g_bar.on = !!n; bar_again(); plat_log("counter %s", n ? "on" : "off"); }
  else if(!strcmp(k, "menu")) { g_menu = !!n; bar_again(); plat_log("menu with buttons %s", n ? "on" : "off"); }
  else if(!strcmp(k, "combo")) { uint32_t c = (uint32_t)n & BUTTONS; if(__builtin_popcount(c) >= 2 && __builtin_popcount(c) <= 4) g_combo = c; }
  else if(!strcmp(k, "btemp")) g_bar.temp = n & 3;
  else if(!strcmp(k, "bpos")) g_bar.pos = n & 3;
  else if(!strcmp(k, "bcol") && n >= 0 && n < 6) g_bar.color = n;
  else if(!strcmp(k, "bsize")) g_bar.size = n & 3;
  else if(!strcmp(k, "ffps")) g_bar.fps = !!n;
  else if(!strcmp(k, "fcol") && n >= 0 && n < 6) g_bar.fcolor = n;
  else if(!strcmp(k, "fsize")) g_bar.fsize = n & 3;
  else if(!strcmp(k, "bback")) g_bar.back = !!n;
  else if(g && !strcmp(k, "gfx")) { g_open = 1; g->gfx = n & 13; if(g->fgx && own_code(g)) { own_code_off(g); plat_log("%s: no sharper picture, the console went off with it in this game", g->tid); } plat_log("%s: picture %d", g->tid, g->gfx); }
  else if(g && !strcmp(k, "res") && n >= 50 && n <= 150) { g_open = 1; g->res = n == 100 ? 0 : n; plat_log("%s: resolution %d%%", g->tid, n); }
  else if(g && !strcmp(k, "fg") && n && g->fgx && t[0] == 'C') plat_log("%s: no pictures in between, the console went off in this game with code of ours on the graphics chip", g->tid);
  else if(g && !strcmp(k, "fg")) { g_open = 1; if(n && !g->fg && (g->slow || (g->usual && g->usual < HOLDS_60)) && g->hz120 == 1) g->hz120 = 0; g->fg = !!n; g->nat = 0; if(n && g->fgok == 2) g->fgok = 0; if(t[0] != 'C') g->fgx = 0; if(g->base == 2) g->base = 0; if(n && g->bad > 1) plat_log("%s: left alone since it closed twice or the console went off: it has to be turned on as well", g->tid);
    else if(n && !game_on(g)) { g->mode = g_active ? MODE_AUTO : MODE_ON; plat_log("%s: on, too", g->tid); }          /* they need the limit gone */
    plat_log("%s: pictures in between %s", g->tid, n ? "wanted" : "not wanted"); }
  else if(g && !strcmp(k, "tempo")) { g_open = 1; g->tempo = !!n; g->tempo_st = PS_NONE; memset(&g->keep, 0, sizeof(g->keep)); plat_log("%s: trials of what holds it at 30 %s", g->tid, n ? "allowed" : "not allowed"); }
  else if(!strcmp(k, "rescan")) games_scan();
  else if(g && !strcmp(k, "hz120")) { int too = n && g->fg && !g->slow && !g->fgx && !(g->usual && g->usual < HOLDS_60); g->hz120 = too ? 1 : !!n == g_hz ? 0 : n ? 1 : 2;
    if(n) { g->hzok = 1; if(too) plat_log("%s: 60 of its own and 60 in between wanted", g->tid); else if(g->fg) { g->fg = 0; plat_log("%s: pictures in between off, they are for 60 Hz in this game", g->tid); } } plat_log("%s: 120 Hz %s", g->tid, n ? "on" : "off"); }
  else if(!strcmp(k, "ui") && n >= 0 && n < 10000000) g_ui = n;
  else if(!strcmp(k, "media")) { if(g_media != !!n) { g_media = !!n; tile_again(); } }
  else if(!strcmp(k, "vrr")) { g_vrr = !!n; if(g_vrr) { g_loose = 1; g_vrr_state = 0; } plat_log("VRR: %s", n ? "wanted" : "not wanted"); }
  else if(!strcmp(k, "loose")) { g_loose = !!n; plat_log("at 120 Hz: %s", n ? "all a game can draw" : "a steady 60 where a game does not come near 120"); }
  else if(!strcmp(k, "fps")) {                  /* the two switches on the first page: 0 = as the games are, 60, 120 */
    int was = g_all; g_open = 1; g_all = g_active = n > 0; if(n > 0) g_hz = n == 120; plat_log("all games: %s", n == 120 ? "up to 120" : n ? "60" : "off");
    for(int i = 0; i < ngames && was != g_all; i++) games[i].mode = MODE_AUTO;          /* what was chosen for one game stays, unless all are switched */
  }
  else if(!strcmp(k, "hz")) { g_hz = !!n; plat_log("120 Hz %s", n ? "on" : "off"); for(int i = 0; i < ngames; i++) games[i].hz120 = 0; }
  else if(g && !strcmp(k, "smooth")) { g->smooth = n ? 0 : 2; plat_log("%s: movement at 60 %s", g->tid, n ? "on" : "off"); }
  else save = 0;
  if(save) config_save();
  app_unlock();
}

static void icon_of(int fd, const char *tid) {
  char path[96] = "";
  app_lock(); game_t *g = game_get(tid, 0); if(g) memcpy(path, g->icon, sizeof(path)); app_unlock();
  FILE *f = path[0] ? fopen(path, "rb") : NULL; struct stat st; size_t n = f && !fstat(fileno(f), &st) && st.st_size > 0 && st.st_size <= 4 << 20 ? (size_t)st.st_size : 0; char *b = n ? malloc(n) : NULL;
  if(b) reply_as(fd, 200, "image/png", b, fread(b, 1, n, f), "max-age=86400"); else reply(fd, 404, "text/plain", "", 0);
  free(b); if(f) fclose(f);
}

static void log_of(int fd, const char *const *names, int n) {
  char path[128], *b = malloc(2 << 20); size_t k = 0; int any = 0;
  for(int i = 0; b && i < n; i++) {
    snprintf(path, sizeof(path), "%s/data/VoidFPS/%s", plat_root(), names[i]); FILE *f = fopen(path, "rb"); if(!f) continue;
    any = 1; k += fread(b + k, 1, (2u << 20) - k, f); fclose(f);
  }
  if(any && !strcmp(names[0], "log.txt")) { app_lock(); k += sum_text(b + k, (2u << 20) - k); app_unlock(); }
  if(any) reply(fd, 200, "text/plain; charset=utf-8", b, k); else reply(fd, 404, "text/plain", "no log", 6);
  free(b);
}

/* The page brings a new version. */
static void update(int fd, const char *url, const char *r, size_t n) {
  char ver[16] = "", sha[72] = ""; const char *len = strcasestr(r, "\r\nContent-Length:"), *body = strstr(r, "\r\n\r\n"), *why = "bad request";
  static pthread_mutex_t one = PTHREAD_MUTEX_INITIALIZER;
  size_t size = len ? strtoul(len + 17, NULL, 10) : 0; uint8_t *b = size && body && size <= UPDATE_MAX ? malloc(size) : NULL;
  arg(url, "v", ver, sizeof(ver)); arg(url, "h", sha, sizeof(sha));
  if(b) {
    size_t k = n - (size_t)(body + 4 - r); ssize_t q;
    if(k > size) k = size;
    memcpy(b, body + 4, k);
    while(k < size && (q = recv(fd, b + k, size - k, 0)) > 0) k += (size_t)q;
    pthread_mutex_lock(&one); why = k == size ? update_take(b, size, ver, sha) : "cut off"; pthread_mutex_unlock(&one);
    free(b);
  }
  if(why) { plat_log("update: %s", why); reply(fd, 400, "text/plain", why, strlen(why)); } else reply(fd, 200, "text/plain", "ok", 2);
}

#ifdef LAB
/* Only in builds made with LAB=1, never in one for others: looks into the running game from a PC, to find out where it waits.
 * /lab/maps, /lab/peek?at=hex&n=bytes, and with the app's header /lab/poke?at=hex&b=hex, at most 64 bytes */
static int lab_pid(void) { static proc_t p[64]; int n = plat_procs(p, 64); for(int i = 0; i < n; i++) if(!strncmp(p[i].tid, "CUSA", 4) || !strncmp(p[i].tid, "PPSA", 4)) return p[i].pid; return 0; }
/* What the system writes down when a program crashes: where it was and who called it. Kept in memory, the last half megabyte */
#include <fcntl.h>
static char klog[1 << 19]; static size_t klog_n; static int klog_st;
static void *klog_read(void *p) {
  (void)p; int f = open("/dev/klog", O_RDONLY); klog_st = f < 0 ? -errno : 1; static char b[4096]; plat_log("lab: the system's own log: %s", f < 0 ? strerror(errno) : "open"); if(f < 0) return NULL;
  for(;;) { ssize_t k = read(f, b, sizeof(b)); if(k <= 0) { klog_st = k < 0 ? -errno : 2; usleep(200000); continue; } for(ssize_t i = 0; i < k; i++) klog[klog_n++ % sizeof(klog)] = b[i]; }
  return NULL;
}
static void lab(int fd, const char *url, int post) {
  if(post && !strncmp(url, "/lab/free?", 10)) { extern int frost_free; char x[4] = ""; arg(url, "on", x, sizeof(x)); frost_free = atoi(x); reply(fd, 200, "text/plain", "ok", 2); return; }
  if(!strcmp(url, "/lab/klog")) { size_t n = klog_n, k = n < sizeof(klog) ? n : sizeof(klog); char *o = malloc(k + 64); if(!o) return; int h = snprintf(o, 64, "[%zu bytes, state %d]\n", n, klog_st); for(size_t i = 0; i < k; i++) o[(size_t)h + i] = klog[(n - k + i) % sizeof(klog)]; reply(fd, 200, "text/plain", o, k + (size_t)h); free(o); return; }
  char a[24] = "", k[136] = ""; arg(url, "at", a, sizeof(a)); uint64_t at = strtoull(a, NULL, 16);
  app_lock(); int pid = lab_pid(), done = 0;
  if(pid && !strcmp(url, "/lab/maps")) {
    static vma_t v[4096]; str_t s = {0}; int n = plat_vmas(pid, v, 4096); app_unlock();
    for(int i = 0; i < n; i++) add(&s, "%llx %llx %d\n", (unsigned long long)v[i].start, (unsigned long long)v[i].end, v[i].prot);
    reply(fd, 200, "text/plain", s.p ? s.p : "", s.n); free(s.p); return;
  }
  if(pid && !strncmp(url, "/lab/peek?", 10)) {
    arg(url, "n", k, sizeof(k)); size_t n = strtoul(k, NULL, 10); uint8_t *b = n && n <= (4 << 20) ? malloc(n) : NULL; app_unlock(); done = !!b;
    /* one after the other, with a pause, and only what is the game's: many at once took a console down */
    static pthread_mutex_t single = PTHREAD_MUTEX_INITIALIZER; pthread_mutex_lock(&single); static vma_t v[4096]; int nv = plat_vmas(pid, v, 4096), in = 0;
    for(int i = 0; i < nv && !in; i++) in = at >= v[i].start && at < v[i].end && (v[i].prot & P_R);
    usleep(4000); if(!in) done = 0;
    for(size_t i = 0; b && in && i < n; i += 65536) { size_t q = n - i < 65536 ? n - i : 65536; if(plat_read(pid, at + i, b + i, q)) { memset(b + i, 0, q); if(!i) done = 0; } usleep(1000); }
    pthread_mutex_unlock(&single);
    if(done) reply(fd, 200, "application/octet-stream", b, n); else reply(fd, 404, "text/plain", "cannot read", 11);
    free(b); return;
  }
  if(pid && post && !strncmp(url, "/lab/poke?", 10) && arg(url, "b", k, sizeof(k))) {
    uint8_t b[64], was[64]; size_t n = strlen(k) / 2; unsigned x; int ok = n && n <= 64 && !(strlen(k) & 1);
    for(size_t i = 0; ok && i < n; i++) { ok = sscanf(k + 2 * i, "%2x", &x) == 1; b[i] = (uint8_t)x; }
    if(ok && !plat_read(pid, at, was, n)) { int q = plat_write_data(pid, at, b, n); if(q == -2) q = plat_write_code(pid, at, b, n); done = !q; plat_log("lab: %llx, %d bytes from %02x: %s", (unsigned long long)at, (int)n, was[0], q ? "not written" : "written"); }
  }
  app_unlock(); reply(fd, done ? 200 : 404, "text/plain", done ? "ok" : pid ? "no" : "no game", done ? 2 : pid ? 2 : 7);
}
#endif

static void serve(int fd) {
  char r[2048], m[8] = "", url[256] = ""; size_t n = 0; ssize_t k;
  struct timeval tv = {5, 0};
  setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv)); setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
  uint64_t from = plat_ms();                   /* all of it, not each piece: one that sends a letter now and then would stay for ever */
  while(n < sizeof(r) - 1 && plat_ms() - from < 6000 && (k = recv(fd, r + n, sizeof(r) - 1 - n, 0)) > 0) { n += (size_t)k; r[n] = 0; if(strstr(r, "\r\n\r\n")) break; }
  r[n] = 0;
  if(sscanf(r, "%7s %255s", m, url) != 2) return;
  int post = !strcmp(m, "POST") && strcasestr(r, "\r\nX-VoidFPS:");     /* other web pages cannot send this */
  if(!strcmp(m, "GET") && (!strcmp(url, "/") || !strncmp(url, "/?", 2))) { static uint64_t last; uint64_t now = plat_ms(); if(now - last > 10000) { last = now; app_lock(); games_scan(); app_unlock(); } /* a drive may have come since */ reply_as(fd, 200, "text/html; charset=utf-8", ui_html, ui_html_len, "no-cache"); }
  else if(!strcmp(m, "GET") && !strcmp(url, "/cache.appcache")) manifest(fd);
  else if(!strcmp(m, "GET") && !strcmp(url, "/api/state")) state_json(fd, 0);
  else if(!strcmp(m, "GET") && !strcmp(url, "/icon.png")) reply_as(fd, 200, "image/png", icon_png, icon_png_len, "no-cache");
  else if(!strcmp(m, "GET") && !strncmp(url, "/icon/", 6) && strlen(url) == 15) icon_of(fd, url + 6);
  else if(!strcmp(m, "GET") && !strcmp(url, "/log")) { static const char *const f[] = {"log.txt"}; log_of(fd, f, 1); }
  else if(!strcmp(m, "GET") && !strcmp(url, "/log/lost")) { static const char *const f[] = {"log.lost.txt", "log.lost.old.txt"}; log_of(fd, f, 2); }          /* from before the console went off, the last time and the one before */
#ifdef LAB
  else if(!strncmp(url, "/lab/", 5)) lab(fd, url, post);
#endif
  else if(post && !strncmp(url, "/api/set?", 9)) { set(url); state_json(fd, 1); }
  else if(post && !strncmp(url, "/api/update?", 12)) update(fd, url, r, n);
  else if(post && !strcmp(url, "/api/quit")) { reply(fd, 200, "text/plain", "ok", 2); quit = 1; }
  else reply(fd, 404, "text/plain", "not found", 9);
}

/* Each on a thread of its own, so that a slow phone or one that says nothing keeps nobody else waiting */
#define GUESTS 12
static volatile int guests;
static void *guest(void *p) { int c = (int)(intptr_t)p; serve(c); close(c); __sync_fetch_and_sub(&guests, 1); return NULL; }
static void welcome(int c) {
  pthread_t th; pthread_attr_t a;
  for(int i = 0; guests >= GUESTS && i < 300 && !quit; i++) usleep(10000);
  if(guests >= GUESTS) { close(c); return; }
  __sync_fetch_and_add(&guests, 1); pthread_attr_init(&a); pthread_attr_setdetachstate(&a, PTHREAD_CREATE_DETACHED); pthread_attr_setstacksize(&a, 256 << 10);
  if(pthread_create(&th, &a, guest, (void *)(intptr_t)c)) guest((void *)(intptr_t)c);
  pthread_attr_destroy(&a);
}

static int listen_on(int port);
/* Can it still be reached? After the console slept its way in may be gone without a word, and the app would find nobody until the file is sent again. */
static int reached(int port) {
  int s = socket(AF_INET, SOCK_STREAM, 0); struct sockaddr_in a = {0};
  a.sin_family = AF_INET; a.sin_port = htons((uint16_t)port); a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  int ok = s >= 0 && !connect(s, (struct sockaddr *)&a, sizeof(a)); if(s >= 0) close(s);
  return ok;
}
static void *web(void *p) {
  int s = *(int *)p, port = getenv("VF_PORT") ? atoi(getenv("VF_PORT")) : PORT, wrong = 0; uint64_t last = plat_ms(), often = getenv("VF_GOOD") ? 1000 : 15000;
  while(!quit) {
    struct pollfd w = {s, POLLIN, 0}; int k = s < 0 ? -1 : poll(&w, 1, 500);
    if(k > 0 && w.revents & POLLIN) { int c = accept(s, NULL, NULL); if(c >= 0) { welcome(c); wrong = 0; continue; } wrong++; }
    else if(k) wrong++;
    if(plat_ms() - last > often && !wrong) { last = plat_ms(); if(!reached(port)) wrong = 3; }
    if(wrong >= 3) { if(s >= 0) close(s); s = listen_on(port); static int said; if((s < 0) != said || s >= 0) plat_log("%s", s < 0 ? "its page cannot be reached, tried again until it can" : "its page can be reached again"); said = s < 0; wrong = said ? 3 : 0; usleep(1000000); }
    else if(k) usleep(100000);
  }
  /* not closed: a copy that comes after this one takes a port where nobody answers for a program that is gone, and this one still gives a game back what it changed */
  return NULL;
}

static void *tile(void *p) {
  static int told;
  static pthread_mutex_t one = PTHREAD_MUTEX_INITIALIZER; pthread_mutex_lock(&one);          /* chosen twice in a row */
  int t = tile_install(*(int *)p, icon_png, icon_png_len);
  if(t >= 0 && told) plat_log("its icon is %s now", g_media ? "under Media" : "among the games");
  else if(t >= 0) {               /* always shown, whatever the notices are set to: it says that the file arrived */
    /* another version than the last time, newer or older: updated. The same one: only loaded. Up to 1.0.0 it was not written down which one it was */
    app_lock(); int new_ = !g_was[0] ? t : strcmp(g_was, VERSION) ? 2 : 0; if(strcmp(g_was, VERSION)) { snprintf(g_was, sizeof(g_was), "%s", VERSION); config_save(); } app_unlock(); told = 1;
    char m[256]; snprintf(m, sizeof(m), "v0idFPS %s\n%s\nCreated by v0idwalker-ai855", VERSION, new_ == 2 ? say()->updated : new_ ? say()->installed : say()->loaded);
    plat_banner(m); plat_log("%s", new_ == 2 ? "updated" : !new_ ? "loaded, the same version as the last time" : t ? g_media ? "installed, its icon is under Media now" : "installed, its icon is among the games now" : "installed already");
  }
  if(t < 0) plat_notify("no icon. Open http://127.0.0.1:%d in the browser", *(int *)p);
  else tile_clean();              /* last: whatever happens there, the new one is in its place */
  pthread_mutex_unlock(&one);
  return NULL;
}

void tile_again(void) {
  static int port; pthread_t th; port = getenv("VF_PORT") ? atoi(getenv("VF_PORT")) : PORT; plat_log("icon: wanted %s", g_media ? "under Media" : "among the games");
  if(!pthread_create(&th, NULL, tile, &port)) pthread_detach(th);
}

static int listen_on(int port) {
  int s = socket(AF_INET, SOCK_STREAM, 0), one = 1;
  struct sockaddr_in a = {0};
  a.sin_family = AF_INET; a.sin_port = htons((uint16_t)port); a.sin_addr.s_addr = htonl(INADDR_ANY);
  setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
#ifdef SO_REUSEPORT
  if(getenv("VF_BOTH")) setsockopt(s, SOL_SOCKET, SO_REUSEPORT, &one, sizeof(one));       /* the tests: as the console does it */
#endif
  if(s >= 0 && !bind(s, (struct sockaddr *)&a, sizeof(a)) && !listen(s, 32)) return s;
  if(s >= 0) close(s);
  return -1;
}

/* A copy sent earlier makes room for this one. */
static int stop_old(int port) {               /* 1 = there was one, and it has been told */
  int s = socket(AF_INET, SOCK_STREAM, 0), was = 0; struct sockaddr_in a = {0}; char b[64];
  struct timeval tv = {2, 0};
  a.sin_family = AF_INET; a.sin_port = htons((uint16_t)port); a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
  if(s >= 0 && !connect(s, (struct sockaddr *)&a, sizeof(a))) { static const char q[] = "POST /api/quit HTTP/1.1\r\nX-VoidFPS: 1\r\n\r\n"; was = 1; send_all(s, q, sizeof(q) - 1); recv(s, b, sizeof(b), 0); }
  if(s >= 0) close(s);
  return was;
}
/* The console lets two programs listen on one port, unlike a PC. Up to 0.48 that was taken for "nobody is here": every version sent without starting the
 * console again ran next to all the others, and all of them changed the same game at once. So whoever is there is asked to go first, one after the
 * other, until nobody answers. 0 = somebody stays */
static int alone(int port) {
  int n = 0; while(n < 40 && stop_old(port)) { n++; usleep(300000); }
  if(n) { plat_log("%s", n < 40 ? "earlier copies were running and have been ended" : "an earlier copy does not end"); usleep(getenv("VF_GOOD") ? 700000 : 2000000); }        /* up to 0.59 they stopped listening first. They give running games back what they changed */
  return n < 40;
}

int main(void) {
  static int port, s;
  pthread_t th, tt;
  port = getenv("VF_PORT") ? atoi(getenv("VF_PORT")) : PORT;
  signal(SIGPIPE, SIG_IGN);
  static char last[400]; int lost = log_keep(last, sizeof(last));            /* before the first line of the new one */
  plat_log("%s starting", VERSION);
  if(lost) plat_log("the console went off, or was switched off, while a game ran. The log until then is kept in log.lost.txt, see /log/lost. Its last line: %s", last);
#ifdef LAB
  plat_log("a build for looking into games from a PC. Not for others");
#endif
         /* first of all: it got here */
  int ok = console_ok(fw, sizeof(fw));
  plat_log("v0idFPS %s by v0idwalker-ai855, system software %s", VERSION, fw);
  if(!ok) { plat_notify("made for 1.00 to 14.42, this console has %s. Nothing was changed", fw); return 1; }
  if(ok == 2) plat_notify("v0idFPS: not tested on %s yet. Please report how it goes", fw);
  plat_start();
  if(update_kept()) return 0;
  if(!alone(port)) { plat_notify("an earlier copy is still running. Please start the console again, then send the file"); return 1; }
  if((s = listen_on(port)) < 0) {
    for(int i = 0; i < 50 && (s = listen_on(port)) < 0; i++) usleep(100000);
    if(s < 0) { plat_notify("port %d is in use", port); return 1; }
  }
  plat_log("listening on %d", port);
  app_lock(); games_scan(); config_load(); between_lost(); start_lost(); vrr_start(); careful_once(); g_open = g_autostart; g_active = g_autostart && g_all; app_unlock();
  if(pthread_create(&th, NULL, web, &s)) { plat_notify("could not start its page"); return 1; }
  plat_log(g_active ? "%s on, %d games. Port %d" : "%s ready, %d games. Open it among the games (port %d)", VERSION, ngames, port);
#ifdef LAB
  static pthread_t tk; pthread_create(&tk, NULL, klog_read, NULL);
#endif
  boot_check(0);
  pthread_create(&tt, NULL, tile, &port);      /* slow, and may fail: on its own */
  uint64_t good = plat_ms() + (getenv("VF_GOOD") ? 500 : 60000);
  while(!quit) {
    app_lock(); int ms = watcher_step(); bar_step(plat_ms()); vrr_step(plat_ms()); app_unlock(); usleep((useconds_t)ms * 1000);
    if(good && plat_ms() > good) { good = 0; update_good(); }
  }
  app_lock(); watcher_quit(); bar_quit(); vrr_quit(); app_unlock();
  for(int i = 0; guests && i < 100; i++) usleep(10000);
  plat_log("stopped");
  return 0;
}
