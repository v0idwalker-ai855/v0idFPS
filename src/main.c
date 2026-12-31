/* SPDX-License-Identifier: GPL-3.0-or-later
 * v0idFPS, by v0idwalker-ai855: start-up, and the page behind the Media tile. */
#include <arpa/inet.h>
#include <netinet/in.h>
#include <pthread.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
#include "game.h"
#include "lang.h"
#include "main.h"
#include "update.h"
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
  add(s, "\"");
  for(; *t; t++) { unsigned char c = (unsigned char)*t; if(c == '"' || c == '\\') add(s, "\\%c", c); else if(c < 32) add(s, " "); else add(s, "%c", c); }
  add(s, "\"");
}

static void send_all(int fd, const void *b, size_t n) {
  const char *p = b;
  while(n) { ssize_t k = send(fd, p, n, 0); if(k <= 0) return; p += k; n -= (size_t)k; }
}
static void reply(int fd, int code, const char *type, const void *b, size_t n) {
  char h[256];
  int k = snprintf(h, sizeof(h), "HTTP/1.1 %d %s\r\nContent-Type: %s\r\nContent-Length: %zu\r\nCache-Control: no-store\r\nConnection: close\r\n\r\n", code, code == 200 ? "OK" : "Error", type, n);
  send_all(fd, h, (size_t)k); send_all(fd, b, n);
}

/* The console's address in the network, for the QR code. Nothing is sent to find it out */
static const char *own_ip(void) {
  static char ip[INET_ADDRSTRLEN]; struct sockaddr_in a = {0}; socklen_t n = sizeof(a); int s = socket(AF_INET, SOCK_DGRAM, 0); ip[0] = 0;
  a.sin_family = AF_INET; a.sin_port = htons(53); a.sin_addr.s_addr = htonl(0x08080808);
  if(s >= 0 && !connect(s, (struct sockaddr *)&a, sizeof(a)) && !getsockname(s, (struct sockaddr *)&a, &n)) inet_ntop(AF_INET, &a.sin_addr, ip, sizeof(ip));
  if(s >= 0) close(s);
  return ip;
}

static void state_json(int fd) {
  str_t s = {0};
  app_lock();
  add(&s, "{\"version\":\"%s\",\"fw\":\"%s\",\"active\":%d,\"autostart\":%d,\"notices\":%d,\"hz\":%d,\"temp\":%d,\"hot\":%d,\"lang\":\"%s\",\"sys\":\"%s\",\"bar\":{\"on\":%d,\"temp\":%d,\"pos\":%d,\"color\":%d,\"size\":%d,\"back\":%d,\"fps\":%d,\"fcolor\":%d,\"fsize\":%d,\"st\":%d,\"menu\":%d,\"combo\":%u},\"games\":[", VERSION, fw, g_active, g_autostart, g_notices, g_hz, g_temp, g_hot, g_lang, lang_system(), g_bar.on, g_bar.temp, g_bar.pos, g_bar.color, g_bar.size, g_bar.back, g_bar.fps, g_bar.fcolor, g_bar.fsize, g_bar_state, g_menu, g_combo);
  for(int i = 0; i < ngames; i++) {
    game_t *g = &games[i];
    add(&s, "%s{\"id\":\"%s\",\"name\":", i ? "," : "", g->tid); add_str(&s, g->name);
    add(&s, ",\"ver\":"); add_str(&s, g->ver);
    add(&s, ",\"on\":%d,\"live\":%d,\"hz120\":%d,\"bad\":%d,\"engine\":%d,\"state\":%d,\"hz\":%d,\"smooth\":%d,\"sm\":%d,\"smhz\":%d,\"fps\":%d,\"own\":%d,\"met\":%d,\"gfx\":%d,\"res\":%d,\"rs\":%d,\"gcan\":%d,\"sh\":%d,\"gs\":%d,\"fg\":%d,\"fgs\":%d,\"gen\":%d,\"fgx\":%d,\"slow\":%d,\"fix\":%d,\"pt\":%d,\"ptv\":\"%s\",\"running\":%d,\"icon\":%d}",
        game_on(g), g->live, game_hz(g), g->bad, g->engine, g->state, g->hz_state, g->smooth != 2, g->sm_state, g->sm_hz, g->fps, g->own_limit, g->met, g->gfx, g->res ? g->res : 100, g->res_state, g->gfx_can, g->sharp, g->gfx_state, g->fg, g->fgs, g->gen, g->fgx, g->slow, g->fixed, g->patch, g->patch_ver, g->running, !!g->icon[0]);
  }
  app_unlock();
  add(&s, "],\"ip\":\"%s\"}", own_ip());
  reply(fd, 200, "application/json; charset=utf-8", s.p, s.n);
  free(s.p);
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
  if(!strcmp(k, "open")) { if(!g_open) { g_active = 1; plat_log("opened, on"); plat_say("%s \xe2\x9c\x93", say()->all); } g_open = 1; }
  else if(!strcmp(k, "active")) {               /* the big switch moves all others */
    g_open = 1; g_active = !!n; plat_log("all games %s", n ? "on" : "off");
    for(int i = 0; i < ngames; i++) games[i].mode = MODE_AUTO;
  }
  else if(g && !strcmp(k, "on")) { g_open = 1; g->mode = !!n == g_active ? MODE_AUTO : n ? MODE_ON : MODE_OFF; if(n) { g->ran |= g->slow; g->bad = g->slow = 0; } plat_log("%s: %s", g->tid, n ? "on" : "off"); }
  else if(!strcmp(k, "lang")) { snprintf(g_lang, sizeof(g_lang), "%s", v); if(strcmp(say()->code, g_lang)) g_lang[0] = 0; }          /* "auto" too */
  else if(!strcmp(k, "autostart")) g_autostart = !!n;
  else if(!strcmp(k, "notices")) g_notices = !!n;
  else if(!strcmp(k, "bar")) { g_bar.on = !!n; plat_log("counter %s", n ? "on" : "off"); }
  else if(!strcmp(k, "menu")) { g_menu = !!n; plat_log("menu with buttons %s", n ? "on" : "off"); }
  else if(!strcmp(k, "combo")) { uint32_t c = (uint32_t)n & BUTTONS; if(__builtin_popcount(c) >= 2 && __builtin_popcount(c) <= 4) g_combo = c; }
  else if(!strcmp(k, "btemp")) g_bar.temp = n & 3;
  else if(!strcmp(k, "bpos")) g_bar.pos = n & 3;
  else if(!strcmp(k, "bcol") && n >= 0 && n < 6) g_bar.color = n;
  else if(!strcmp(k, "bsize")) g_bar.size = n & 3;
  else if(!strcmp(k, "ffps")) g_bar.fps = !!n;
  else if(!strcmp(k, "fcol") && n >= 0 && n < 6) g_bar.fcolor = n;
  else if(!strcmp(k, "fsize")) g_bar.fsize = n & 3;
  else if(!strcmp(k, "bback")) g_bar.back = !!n;
  else if(g && !strcmp(k, "gfx")) { g_open = 1; g->gfx = n & 13; plat_log("%s: picture %d", g->tid, g->gfx); }
  else if(g && !strcmp(k, "res") && n >= 50 && n <= 150) { g_open = 1; g->res = n == 100 ? 0 : n; plat_log("%s: resolution %d%%", g->tid, n); }
  else if(g && !strcmp(k, "fg")) { g_open = 1; g->fg = !!n; g->fgx = 0; if(g->base == 2) g->base = 0; if(n && !game_on(g)) { g->mode = g_active ? MODE_AUTO : MODE_ON; plat_log("%s: on, too", g->tid); }          /* they need the limit gone */
    plat_log("%s: pictures in between %s", g->tid, n ? "wanted" : "not wanted"); }
  else if(!strcmp(k, "rescan")) games_scan();
  else if(g && !strcmp(k, "hz120")) { g->hz120 = !!n == g_hz ? 0 : n ? 1 : 2; plat_log("%s: 120 Hz %s", g->tid, n ? "on" : "off"); }
  else if(!strcmp(k, "hz")) { g_hz = !!n; plat_log("120 Hz %s", n ? "on" : "off"); for(int i = 0; i < ngames; i++) games[i].hz120 = 0; }
  else if(g && !strcmp(k, "smooth")) { g->smooth = n ? 0 : 2; plat_log("%s: movement at 60 %s", g->tid, n ? "on" : "off"); }
  else save = 0;
  if(save) config_save();
  app_unlock();
}

static void icon_of(int fd, const char *tid) {
  char path[96] = "";
  app_lock(); game_t *g = game_get(tid, 0); if(g) memcpy(path, g->icon, sizeof(path)); app_unlock();
  FILE *f = path[0] ? fopen(path, "rb") : NULL; char *b = f ? malloc(4 << 20) : NULL;
  if(b) reply(fd, 200, "image/png", b, fread(b, 1, 4 << 20, f)); else reply(fd, 404, "text/plain", "", 0);
  free(b); if(f) fclose(f);
}

static void log_of(int fd) {
  char path[128]; snprintf(path, sizeof(path), "%s/data/VoidFPS/log.txt", plat_root());
  FILE *f = fopen(path, "rb"); char *b = f ? malloc(2 << 20) : NULL;
  if(b) reply(fd, 200, "text/plain; charset=utf-8", b, fread(b, 1, 2 << 20, f)); else reply(fd, 404, "text/plain", "no log", 6);
  free(b); if(f) fclose(f);
}

/* The page brings a new version. */
static void update(int fd, const char *url, const char *r, size_t n) {
  char ver[16] = "", sha[72] = ""; const char *len = strcasestr(r, "\r\nContent-Length:"), *body = strstr(r, "\r\n\r\n"), *why = "bad request";
  size_t size = len ? strtoul(len + 17, NULL, 10) : 0; uint8_t *b = size && body && size <= UPDATE_MAX ? malloc(size) : NULL;
  arg(url, "v", ver, sizeof(ver)); arg(url, "h", sha, sizeof(sha));
  if(b) {
    size_t k = n - (size_t)(body + 4 - r); ssize_t q;
    if(k > size) k = size;
    memcpy(b, body + 4, k);
    while(k < size && (q = recv(fd, b + k, size - k, 0)) > 0) k += (size_t)q;
    why = k == size ? update_take(b, size, ver, sha) : "cut off";
    free(b);
  }
  if(why) { plat_log("update: %s", why); reply(fd, 400, "text/plain", why, strlen(why)); } else reply(fd, 200, "text/plain", "ok", 2);
}

static void serve(int fd) {
  char r[2048], m[8] = "", url[256] = ""; size_t n = 0; ssize_t k;
  struct timeval tv = {5, 0};
  setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv)); setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
  while(n < sizeof(r) - 1 && (k = recv(fd, r + n, sizeof(r) - 1 - n, 0)) > 0) { n += (size_t)k; r[n] = 0; if(strstr(r, "\r\n\r\n")) break; }
  r[n] = 0;
  if(sscanf(r, "%7s %255s", m, url) != 2) return;
  int post = !strcmp(m, "POST") && strcasestr(r, "\r\nX-VoidFPS:");     /* other web pages cannot send this */
  if(!strcmp(m, "GET") && (!strcmp(url, "/") || !strncmp(url, "/?", 2))) reply(fd, 200, "text/html; charset=utf-8", ui_html, ui_html_len);
  else if(!strcmp(m, "GET") && !strcmp(url, "/api/state")) state_json(fd);
  else if(!strcmp(m, "GET") && !strcmp(url, "/icon.png")) reply(fd, 200, "image/png", icon_png, icon_png_len);
  else if(!strcmp(m, "GET") && !strncmp(url, "/icon/", 6) && strlen(url) == 15) icon_of(fd, url + 6);
  else if(!strcmp(m, "GET") && !strcmp(url, "/log")) log_of(fd);
  else if(post && !strncmp(url, "/api/set?", 9)) { set(url); state_json(fd); }
  else if(post && !strncmp(url, "/api/update?", 12)) update(fd, url, r, n);
  else if(post && !strcmp(url, "/api/quit")) { reply(fd, 200, "text/plain", "ok", 2); quit = 1; }
  else reply(fd, 404, "text/plain", "not found", 9);
}

static void *web(void *p) {
  int s = *(int *)p;
  while(!quit) { int c = accept(s, NULL, NULL); if(c < 0) { usleep(100000); continue; } serve(c); close(c); }
  close(s);
  return NULL;
}

static void *tile(void *p) {
  int t = tile_install(*(int *)p, icon_png, icon_png_len);
  if(t >= 0) {               /* always shown, whatever the notices are set to: it says that the file arrived */
    char m[256]; snprintf(m, sizeof(m), "v0idFPS %s\n%s\nCreated by v0idwalker-ai855", VERSION, t == 2 ? say()->updated : say()->installed);
    plat_banner(m); plat_log("%s", t == 2 ? "updated" : t ? "installed, its icon is in Media now" : "installed already");
  }
  if(t < 0) plat_notify("no icon. Open http://127.0.0.1:%d in the browser", *(int *)p);
  return NULL;
}

static int listen_on(int port) {
  int s = socket(AF_INET, SOCK_STREAM, 0), one = 1;
  struct sockaddr_in a = {0};
  a.sin_family = AF_INET; a.sin_port = htons((uint16_t)port); a.sin_addr.s_addr = htonl(INADDR_ANY);
  setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
  if(s >= 0 && !bind(s, (struct sockaddr *)&a, sizeof(a)) && !listen(s, 8)) return s;
  if(s >= 0) close(s);
  return -1;
}

/* A copy sent earlier makes room for this one. */
static void stop_old(int port) {
  int s = socket(AF_INET, SOCK_STREAM, 0); struct sockaddr_in a = {0}; char b[64];
  struct timeval tv = {2, 0};
  a.sin_family = AF_INET; a.sin_port = htons((uint16_t)port); a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
  if(!connect(s, (struct sockaddr *)&a, sizeof(a))) { static const char q[] = "POST /api/quit HTTP/1.1\r\nX-VoidFPS: 1\r\n\r\n"; send_all(s, q, sizeof(q) - 1); recv(s, b, sizeof(b), 0); }
  close(s);
}

int main(void) {
  static int port, s;
  pthread_t th, tt;
  port = getenv("VF_PORT") ? atoi(getenv("VF_PORT")) : PORT;
  signal(SIGPIPE, SIG_IGN);
  plat_log("%s starting", VERSION);         /* first of all: it got here */
  int ok = console_ok(fw, sizeof(fw));
  plat_log("v0idFPS %s by v0idwalker-ai855, system software %s", VERSION, fw);
  if(!ok) { plat_notify("made for 1.00 to 14.42, this console has %s. Nothing was changed", fw); return 1; }
  if(ok == 2) plat_notify("v0idFPS: not tested on %s yet. Please report how it goes", fw);
  plat_start();
  if(update_kept()) return 0;
  if((s = listen_on(port)) < 0) {
    stop_old(port);
    for(int i = 0; i < 50 && (s = listen_on(port)) < 0; i++) usleep(100000);
    if(s < 0) { plat_notify("port %d is in use", port); return 1; }
  }
  plat_log("listening on %d", port);
  app_lock(); games_scan(); config_load(); between_lost(); start_lost(); g_active = g_open = g_autostart; app_unlock();
  if(pthread_create(&th, NULL, web, &s)) { plat_notify("could not start its page"); return 1; }
  plat_log(g_active ? "%s on, %d games. Port %d" : "%s ready, %d games. Open it in Media (port %d)", VERSION, ngames, port);
  pthread_create(&tt, NULL, tile, &port);      /* slow, and may fail: on its own */
  uint64_t good = plat_ms() + (getenv("VF_GOOD") ? 500 : 60000);
  while(!quit) {
    app_lock(); int ms = watcher_step(); bar_step(plat_ms()); app_unlock(); usleep((useconds_t)ms * 1000);
    if(good && plat_ms() > good) { good = 0; update_good(); }
  }
  app_lock(); watcher_quit(); bar_quit(); app_unlock();
  plat_log("stopped");
  return 0;
}
