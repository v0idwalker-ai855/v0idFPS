/* SPDX-License-Identifier: GPL-3.0-or-later
 * The counter on top of the game. What draws it is PrefBar's renderer, which
 * ../bar/bar.elf puts into the system's screen; here the text is written and
 * sent to it, on this console only. Games are not touched for it. */
#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/socket.h>
#include <unistd.h>
#include "prefbar/telemetry_wire.h"
#include "bar.h"
#include "game.h"
#include "main.h"
#include "update.h"

bar_t g_bar = {0, 3, 0, 0, 0, 1, 1, 0, 1};
int g_bar_state, g_menu;
uint32_t g_combo = 6;                          /* L3 + R3 */
static const float colors[][3] = {{1, 1, 1}, {.36f, .88f, .65f}, {1, .83f, .25f}, {.35f, .78f, 1}, {1, .45f, .42f}, {1, .5f, .85f}};
static const uint16_t sizes[] = {24, 32, 44, 60};
static int ears = -1, udp = -1, shown, tries, home;
static uint64_t seq, since, next, again;

/* A renderer leaves the number of the process it lives in, the system's screen. */
static int lives_in(const char *file) {
  char p[160]; int pid = 0; snprintf(p, sizeof(p), "%s/system_tmp/%s", plat_root(), file);
  FILE *f = fopen(p, "r"); if(!f) return 0;
  if(fscanf(f, "%d", &pid) != 1) pid = 0;
  fclose(f);
  return pid > 0 && plat_alive(pid) ? pid : 0;
}
/* It gave up, and says so in its log. */
static int parked(void) {
  char p[160], l[200]; int yes = 0; snprintf(p, sizeof(p), "%s/system_tmp/v0idfps_bar2.log", plat_root());
  FILE *f = tries ? fopen(p, "r") : NULL; if(!f) return 0;
  while(fgets(l, sizeof(l), f)) yes |= !strncmp(l, "renderer parked", 15);
  fclose(f);
  return yes;
}
static void tell(const char *path) {
  char p[160], l[200]; snprintf(p, sizeof(p), "%s%s", plat_root(), path);
  FILE *f = fopen(p, "r"); if(!f) return;
  for(int i = 0; i < 24 && fgets(l, sizeof(l), f); i++) { l[strcspn(l, "\r\n")] = 0; plat_log("  %s", l); }
  fclose(f);
}
/* PrefBar itself keeps this file locked while it runs. */
static int prefbar_open(void) {
  if(lives_in("prefbar_shellui.pid")) return 1;
  char p[160]; snprintf(p, sizeof(p), "%s/system_tmp/prefbar.lock", plat_root());
  int fd = open(p, O_RDWR), busy = 0; if(fd < 0) return 0;
  if(flock(fd, LOCK_EX | LOCK_NB)) busy = 1; else flock(fd, LOCK_UN);
  close(fd);
  return busy;
}

/* The part that draws takes the counter away when it has heard nothing for two seconds. Reading through a game can keep everything else waiting for longer
 * than that, and it went and came back all the time (seen on a console). So the last numbers are said again meanwhile, by a thread of their own */
static prefbar_wire_t kept; static uint64_t kept_at, real_at; static pthread_mutex_t kept_lock = PTHREAD_MUTEX_INITIALIZER;
static void out(const prefbar_wire_t *w) {
  struct sockaddr_in a = {0}; a.sin_family = AF_INET; a.sin_addr.s_addr = htonl(INADDR_LOOPBACK); a.sin_port = htons((uint16_t)(getenv("VF_BAR") ? atoi(getenv("VF_BAR")) : (int)PREFBAR_WIRE_PORT));
  sendto(udp, w, sizeof(*w), 0, (struct sockaddr *)&a, sizeof(a));
}
static void *again_(void *p) {
  (void)p;
  for(;;) {
    usleep(300000); uint64_t now = plat_ms(); pthread_mutex_lock(&kept_lock);
    if((kept.flags & PREFBAR_WIRE_FLAG_OVERLAY_ENABLED) && now - kept_at > 1300 && now - real_at < 20000) { kept.sequence = ++seq; kept_at = now; out(&kept); }
    pthread_mutex_unlock(&kept_lock);
  }
  return NULL;
}

static void put(const game_t *g) {
  prefbar_wire_t w; size_t n = PREFBAR_ROW_LEN; int cpu, gpu, rows = 0; char c[24] = "", d[24] = "";
  const float *one = colors[g_bar.fcolor], *two = colors[g_bar.color]; uint16_t big = sizes[g_bar.fsize];
  memset(&w, 0, sizeof(w));
  w.magic = PREFBAR_WIRE_MAGIC; w.version = PREFBAR_WIRE_VERSION; w.size = sizeof(w); 
  w.corner = (uint8_t)g_bar.pos; w.background_enabled = (uint8_t)g_bar.back; w.background_opacity = 55; w.spacing = PREFBAR_SPACING_NORMAL;
  if(!g_bar.fps) { one = two; big = sizes[g_bar.size]; }
  w.font_size = big; w.font2 = sizes[g_bar.size]; w.margin_x = w.margin_y = 24; w.a = 1;
  w.r = one[0]; w.g = one[1]; w.b = one[2]; w.r2 = two[0]; w.g2 = two[1]; w.b2 = two[2];
  w.flags = PREFBAR_WIRE_FLAG_TEXT_SHADOW | (g && g_bar.on ? PREFBAR_WIRE_FLAG_OVERLAY_ENABLED : 0);
  w.combo = g && g_menu ? g_combo : 0;
  /* a short gap in the count is not shown: the last number stays for a few seconds, of the same game only */
  static int fps, gen; static uint64_t seen; static char of[10]; uint64_t at = plat_ms();
  if(g && g->fps > 0) { fps = g->fps; gen = g->gen; seen = at; memcpy(of, g->tid, 10); } else if(!g || memcmp(of, g->tid, 10) || at - seen > (getenv("VF_GOOD") ? 600 : 5000)) fps = gen = 0;
  if(g_bar.fps) { if(fps > 0 && gen > 0) snprintf(w.text[rows++], n, "%d FPS (%d + %d FG)", fps + gen, fps, gen); else if(fps > 0) snprintf(w.text[rows++], n, "%d FPS", fps); else snprintf(w.text[rows++], n, "-- FPS"); }
  plat_temps(&cpu, &gpu);
  if((g_bar.temp & 1) && cpu > 0) snprintf(c, sizeof(c), "CPU %dC", cpu);
  if((g_bar.temp & 2) && gpu > 0) snprintf(d, sizeof(d), "GPU %dC", gpu);
  if(c[0] || d[0]) snprintf(w.text[rows++], n, "%s%s%s", c, c[0] && d[0] ? "  " : "", d);
  if(!rows) w.flags &= (uint8_t)~PREFBAR_WIRE_FLAG_OVERLAY_ENABLED;
  w.rows = (uint8_t)(rows ? rows : 1);
  if(udp < 0 && (udp = socket(AF_INET, SOCK_DGRAM, 0)) < 0) return;
  static int runs; if(!runs) { pthread_t th; runs = 1; if(!pthread_create(&th, NULL, again_, NULL)) pthread_detach(th); }
  pthread_mutex_lock(&kept_lock); w.sequence = ++seq; kept = w; kept_at = real_at = plat_ms(); out(&w); pthread_mutex_unlock(&kept_lock);
}

/* The renderer says when the buttons were held. */
static void listen_menu(uint64_t now) {
  static uint64_t last; char b[8]; struct sockaddr_in a = {0};
  if(!g_menu) { if(ears >= 0) { close(ears); ears = -1; } return; }
  if(ears < 0) {
    if((ears = socket(AF_INET, SOCK_DGRAM, 0)) < 0) return;
    a.sin_family = AF_INET; a.sin_addr.s_addr = htonl(INADDR_LOOPBACK); a.sin_port = htons((uint16_t)(getenv("VF_MENU") ? atoi(getenv("VF_MENU")) : (int)V0IDFPS_MENU_PORT));
    fcntl(ears, F_SETFL, O_NONBLOCK);
    if(bind(ears, (struct sockaddr *)&a, sizeof(a))) { close(ears); ears = -1; return; }
  }
  ssize_t k = recv(ears, b, sizeof(b), 0);
  if(k != 4 || memcmp(b, "menu", 4) || now - last < 3000) return;
  last = now; int r = plat_open_page(); plat_log("menu: opened with the buttons (0x%x)", (unsigned)r);
}

static uint64_t there;                       /* since when the counter is in it */
static int ends, rest;                       /* how often the system's screen went away with the counter in it; left alone since */
void bar_again(void) { ends = rest = 0; }
/* When its drawing part was sent last, also by an earlier copy of this program: it may be on its way into the system's screen right now, and a second one
 * must not go there next to it. The time is that of the console since its start, so a note from before a restart is of no use, and too late to be true */
static void sent(uint64_t *at) {
  char p[160]; unsigned long long v = 0; snprintf(p, sizeof(p), "%s/system_tmp/v0idfps_bar2.sent", plat_root());
  FILE *f = fopen(p, *at ? "w" : "r"); if(!f) return;
  if(*at) fprintf(f, "%llu\n", (unsigned long long)*at); else if(fscanf(f, "%llu", &v) == 1) *at = v;
  fclose(f);
}
void bar_step(uint64_t now) {
  static int asked; if(!asked) { uint64_t at = 0, most = getenv("VF_GOOD") ? 4000 : 90000; asked = 1; sent(&at); if(at && at <= now && now - at < most) again = at + most; }
  int want = (g_bar.on || g_menu) && !rest;
  listen_menu(now);
  if(now < next) return;
  next = now + (getenv("VF_GOOD") ? 300 : 1000);
  const game_t *g = NULL;
  for(int i = 0; i < ngames && !g; i++) if(games[i].running) g = &games[i];
  if(!g || !want) { since = 0; if(!want) { g_bar_state = rest ? 3 : 0; tries = 0; again = 0; } }
  else if(!since) since = now;
  if(home && !lives_in("v0idfps_bar2.pid") && want) since = now;       /* also seen without a game */
  if(!since) { if(shown) { put(NULL); shown--; } return; }                /* more than once: one may get lost */
  if(prefbar_open()) { if(g_bar_state != 4) plat_log("counter: PrefBar is open and shows its own"); g_bar_state = 4; return; }
  int pid = lives_in("v0idfps_bar2.pid");
  if(home && pid != home) {                    /* the system's screen was started again: perhaps because of this */
    /* that is also how the console goes to sleep, or off: what its owner has chosen stays chosen. Once more, and if it happens again not until the next start */
    if(now - there > 300000) ends = 0;         /* it was there for long: not because of this */
    home = 0; shown = 0; tries = 0; since = again = now; rest = ++ends > 1;
    plat_log("counter: the system's screen was started again%s", rest ? ", for the second time: no counter until it is switched on again" : ""); tell("/system_tmp/v0idfps_bar2.log");
    if(rest) g_bar_state = 3;
    return;
  }
  if(pid) {
    if(g_bar_state != 2) { plat_log("counter: shown on top of the game"); tell("/data/VoidFPS/bar.log"); tell("/system_tmp/v0idfps_bar2.log"); }
    if(!home) there = now;
    home = pid; g_bar_state = 2; tries = 0; put(g); shown = 4; return;
  }
  if(g_bar_state != 3) g_bar_state = 1;
  if(now - since < (getenv("VF_GOOD") ? 500 : 8000) || g_bar_state == 3 || (now < again && !parked())) return;      /* not while a game is starting */
  if(tries++) { g_bar_state = 3; plat_log("counter: could not be shown"); tell("/data/VoidFPS/bar.log"); tell("/system_tmp/v0idfps_bar2.log"); return; }
  again = now + (getenv("VF_GOOD") ? 2000 : 90000);
  { char p[160]; snprintf(p, sizeof(p), "%s/system_tmp/v0idfps_bar2.log", plat_root()); unlink(p); }
  sent(&now);
  plat_log("counter: next: its drawing part goes into the system's screen"); plat_log_sync();
  plat_log("counter: %s", loader_send(bar_elf, bar_elf_len) ? "no loader on port 9021" : "its drawing part is started");
}

void bar_quit(void) { if(shown) { put(NULL); put(NULL); } }
