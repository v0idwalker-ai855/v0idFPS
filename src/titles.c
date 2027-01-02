/* SPDX-License-Identifier: GPL-3.0-or-later
 * The installed games, their versions, and the settings file. */
#include <ctype.h>
#include <dirent.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "vrr.h"
#include "game.h"
#include "bar.h"
#include "lang.h"
#include "boot.h"
#include "unreal.h"

game_t games[MAX_GAMES];
int g_all = 1;                       /* the big switch as it was left: the next start of the app goes by it */
char g_was[16]; int g_plays; int g_loose, g_media, g_ui;
int ngames, g_active, g_hz, g_open, g_autostart, g_notices;
static pthread_mutex_t mtx = PTHREAD_MUTEX_INITIALIZER;
void app_lock(void) { pthread_mutex_lock(&mtx); }
int app_trylock(void) { return !pthread_mutex_trylock(&mtx); }
void app_unlock(void) { pthread_mutex_unlock(&mtx); }

/* Titles that already manage their own frame rate: homebrew ports. */
static const char *const skip[] = {"PPSA91988", "PPSA91989"};

static int is_tid(const char *s) {
  if(strncmp(s, "CUSA", 4) && strncmp(s, "PPSA", 4)) return 0;
  for(int i = 4; i < 9; i++) if(!isdigit((unsigned char)s[i])) return 0;
  if(s[9]) return 0;
  for(size_t i = 0; i < sizeof(skip) / sizeof(*skip); i++) if(!strcmp(s, skip[i])) return 0;
  return 1;
}

/* This one can stand still for ever above 30: the graphics chip starts on parts
 * of the next picture before the last one is done, and both wait for each other
 * (found out by theghostonline). 2 = says so */
int known_freeze(const char *tid) { return !strcmp(tid, "CUSA08519") || !strcmp(tid, "CUSA03041") || !strcmp(tid, "CUSA08568"); }

/* People have reported these to go too fast without their limit, and their clock
 * is not found yet. They keep it until their owner says otherwise. */
static int known_fast(const char *tid) {
  static const char *const t[] = {"PPSA01547", "PPSA29660", "PPSA38500"};
  for(size_t i = 0; i < sizeof(t) / sizeof(t[0]); i++) if(!strcmp(t[i], tid)) return 1;
  return 0;
}

game_t *game_get(const char *tid, int add) {
  for(int i = 0; i < ngames; i++) if(!strcmp(games[i].tid, tid)) return &games[i];
  if(!add || ngames >= MAX_GAMES || !is_tid(tid)) return NULL;
  game_t *g = &games[ngames++];
  memset(g, 0, sizeof(*g));
  snprintf(g->tid, sizeof(g->tid), "%s", tid);
  snprintf(g->name, sizeof(g->name), "%s", tid);
  g->slow = known_freeze(tid) ? 2 : known_fast(tid);
  return g;
}

/* All games follow the big switch, but for those whose own was moved and those
 * that closed twice. */
/* Pictures in between are for an output of 60 Hz: who wants them for a game does not get 120 in it. Unless 120 are switched on for that very game as well:
 * then 60 of its own and 60 in between, for a game that holds 60. One that is known not to is not asked to */
int game_both(const game_t *g) { return g->fg && !g->fgx && !g->slow && g->hz120 == 1; }
void game_played(game_t *g) { if(g->last && g->last == g_plays) return; g->last = ++g_plays; config_save(); }
int game_hz(const game_t *g) { if(game_both(g)) return 1; if(g->fg && g->nat != 1 && !g->fgx) return 0; return g->hz120 == 1 || (!g->hz120 && g_hz); }
int game_on(const game_t *g) { return g->bad < 2 && (g->mode == MODE_ON || (g->mode == MODE_AUTO && g_active)); }

char g_lang[4];
/* The system's numbers for its languages, those we have. */
const char *lang_system(void) {
  static const char *const by[] = {"ja", "en", "fr", "es", "de", "it", "", "pt", "ru", "ko", "zh", "zh", "", "", "", "", "pl", "pt", "en", "tr", "es", "ar", "fr", "", "", "", "", "th", "vi", "id"};
  static int l = -2;
  if(l == -2) { l = plat_lang(); plat_log("language of the system: %d", l); }
  return l >= 0 && l < (int)(sizeof(by) / sizeof(*by)) ? by[l] : "";
}
const notice_t *say(void) {
  const char *c = g_lang[0] ? g_lang : lang_system();
  for(int i = 0; i < nnotices; i++) if(!strcmp(notices[i].code, c)) return &notices[i];
  return &notices[0];
}

static char *slurp(const char *path, size_t *len) {
  FILE *f = fopen(path, "rb");
  if(!f) return NULL;
  char *b = malloc(512 * 1024 + 1);
  size_t n = b ? fread(b, 1, 512 * 1024, f) : 0;
  fclose(f);
  if(b) b[n] = 0;
  *len = n;
  return b;
}

/* The string value after "key", reading from p. Good enough for param.json. */
static int json_str(const char *p, const char *key, char *out, size_t cap) {
  char pat[48];
  snprintf(pat, sizeof(pat), "\"%s\"", key);
  if(!p || !(p = strstr(p, pat))) return 0;
  p += strlen(pat);
  while(*p && *p != ':') p++;
  while(*p && *p != '"') p++;
  if(!*p) return 0;
  size_t n = 0;
  for(p++; *p && *p != '"'; p++) {
    if(*p == '\\' && p[1] == 'u') {            /* \u00e9 */
      unsigned c = 0;
      if(sscanf(p + 2, "%4x", &c) != 1 || strlen(p) < 6) break;
      p += 5;
      if(c < 0x80) { if(n + 1 < cap && c) out[n++] = (char)c; }
      else if(c < 0x800) { if(n + 2 < cap) { out[n++] = (char)(0xc0 | c >> 6); out[n++] = (char)(0x80 | (c & 63)); } }
      else if(c < 0xd800 || c > 0xdfff) { if(n + 3 < cap) { out[n++] = (char)(0xe0 | c >> 12); out[n++] = (char)(0x80 | (c >> 6 & 63)); out[n++] = (char)(0x80 | (c & 63)); } }
      continue;
    }
    if(*p == '\\' && p[1]) p++;
    if(n + 1 < cap) out[n++] = *p;
  }
  out[n] = 0;
  return 1;
}

static int read_json(const char *path, game_t *g) {
  size_t n; char *b = slurp(path, &n), v[24], lang[16];
  if(!b) return 0;
  if(json_str(b, "contentVersion", v, sizeof(v))) snprintf(g->ver, sizeof(g->ver), "%s", v);
  const char *may = strstr(b, "\"attribute3\""); if(may && (may = strchr(may, ':'))) g->hz_may = strtoul(may + 1, NULL, 0) & 0x40 ? 1 : 2;
  char key[24] = "en-US"; const char *at = NULL;
  if(json_str(b, "defaultLanguage", lang, sizeof(lang))) snprintf(key, sizeof(key), "\"%s\"", lang), at = strstr(b, key);
  /* the first match may be the value of defaultLanguage itself */
  const char *again = at ? strstr(at + 1, key) : NULL;
  if(!json_str(again ? again : at, "titleName", g->name, sizeof(g->name))) json_str(b, "titleName", g->name, sizeof(g->name));
  free(b);
  return g->ver[0] != 0;
}

static uint32_t le32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }

static int read_sfo(const char *path, game_t *g) {
  size_t n; uint8_t *b = (uint8_t *)slurp(path, &n);
  if(!b) return 0;
  int ok = 0;
  if(n >= 20 && !memcmp(b, "\0PSF", 4)) {
    uint32_t keys = le32(b + 8), data = le32(b + 12), cnt = le32(b + 16);
    char app[24] = "", ver[24] = "";
    for(uint32_t i = 0; i < cnt && 20 + (size_t)i * 16 + 16 <= n; i++) {
      const uint8_t *e = b + 20 + i * 16;
      size_t k = (size_t)keys + (e[0] | e[1] << 8), len = le32(e + 4), d = (size_t)data + le32(e + 12);
      if(k >= n || d >= n || len > n - d) continue;
      const char *key = (char *)b + k;
      if(!strcmp(key, "TITLE")) snprintf(g->name, sizeof(g->name), "%.*s", (int)len, b + d);
      else if(!strcmp(key, "APP_VER")) snprintf(app, sizeof(app), "%.*s", (int)len, b + d);
      else if(!strcmp(key, "VERSION")) snprintf(ver, sizeof(ver), "%.*s", (int)len, b + d);
    }
    snprintf(g->ver, sizeof(g->ver), "%s", app[0] ? app : ver);
    ok = g->ver[0] != 0;
  }
  free(b);
  return ok;
}

static void read_meta(game_t *g) {
  static const char *const at[] = {"/user/appmeta/%s", "/user/appmeta/external/%s", "/system_data/priv/appmeta/%s", "/mnt/ext0/user/appmeta/%s",
    "/mnt/ext1/user/appmeta/%s", "/user/app/%s/sce_sys", "/user/app/%s", "/mnt/ext0/user/app/%s", "/mnt/ext1/user/app/%s"};
  char dir[128], p[192]; struct stat st;
  for(size_t i = 0; i < sizeof(at) / sizeof(*at); i++) {
    char rel[96];
    snprintf(rel, sizeof(rel), at[i], g->tid);
    snprintf(dir, sizeof(dir), "%s%s", plat_root(), rel);
    if(!g->icon[0]) {
      snprintf(p, sizeof(p), "%s/icon0.png", dir);
      if(!stat(p, &st) && strlen(p) < sizeof(g->icon)) memcpy(g->icon, p, strlen(p) + 1);
    }
    if(g->ver[0]) continue;
    snprintf(p, sizeof(p), "%s/param.json", dir);
    if(read_json(p, g)) continue;
    snprintf(p, sizeof(p), "%s/param.sfo", dir);
    read_sfo(p, g);
  }
}

void game_meta(game_t *g) { g->ver[0] = 0; read_meta(g); }

void games_scan(void) {
  static const char *const dirs[] = {"/user/appmeta", "/user/appmeta/external", "/system_data/priv/appmeta", "/mnt/ext0/user/appmeta",
    "/mnt/ext1/user/appmeta", "/user/app", "/mnt/ext0/user/app", "/mnt/ext1/user/app"};
  static int told = -1; char path[128];
  for(size_t i = 0; i < sizeof(dirs) / sizeof(*dirs); i++) {
    snprintf(path, sizeof(path), "%s%s", plat_root(), dirs[i]);
    DIR *d = opendir(path);
    if(!d) continue;
    for(struct dirent *e; (e = readdir(d));) if(is_tid(e->d_name)) game_get(e->d_name, 1);
    closedir(d);
  }
  for(int i = 0; i < ngames; i++) { games[i].ver[0] = 0; read_meta(&games[i]); }
  if(ngames != told) plat_log("%d games installed", told = ngames);
}

/* The sharper picture of other engines than Unreal (which has its own), and pictures in between in PS4 games: both put our own code into the running
 * game, and for that the system's list of the game's memory is changed from outside while the system uses it. A console went off right there. So up
 * to 0.59 a choice was made without knowing that: it is taken back once, for all. Who wants them switches them on again, game by game */
static int careful = 1;
int own_code(const game_t *g) { return g->tid[0] == 'C' && (g->fg || ((g->gfx & GFX_SHARP) && g->engine != ENG_UNREAL)); }
void own_code_off(game_t *g) { g->fg = 0; if(g->engine != ENG_UNREAL) g->gfx &= ~GFX_SHARP; }
void careful_once(void) {
  if(careful) return;
  careful = 1; for(int i = 0; i < ngames; i++) if(own_code(&games[i])) { plat_log("%s: %s%s%s switched off by this version: they can make the console go off. They can be switched on again in the app", games[i].tid, games[i].fg ? "pictures in between" : "", games[i].fg && games[i].gfx & GFX_SHARP ? " and " : "", games[i].gfx & GFX_SHARP ? "the sharper picture" : ""); own_code_off(&games[i]); }
  config_save();
}

static void cfg_path(char *p, size_t n) { snprintf(p, n, "%s/data/VoidFPS/config.txt", plat_root()); }

void config_save(void) {
  char p[128], t[136];
  cfg_path(p, sizeof(p)); snprintf(t, sizeof(t), "%s.new", p);
  FILE *f = fopen(t, "w");
  if(!f) return;
  fprintf(f, "autostart %d\nnotices %d\nhz %d\nall %d\nloose %d\nmedia %d\nvrr %d\nui %d\n", g_autostart, g_notices, g_hz, g_all, g_loose, g_media, g_vrr, g_ui);
  fprintf(f, "counter %d %d %d %d %d %d %d %d %d\n", g_bar.on, g_bar.temp, g_bar.pos, g_bar.color, g_bar.size, g_bar.back, g_bar.fps, g_bar.fcolor, g_bar.fsize);
  fprintf(f, "boot %d\n", g_boot);
  if(careful) fprintf(f, "careful 1\n");
  if(g_was[0]) fprintf(f, "version %s\n", g_was);
  if(g_lang[0]) fprintf(f, "lang %s\n", g_lang);
  for(int i = 0; i < ngames; i++) {
    game_t *g = &games[i];
    if(g->met) fprintf(f, "met %s\n", g->tid);
    if(g->last) fprintf(f, "played %s %d\n", g->tid, g->last);
    if(g->usual) fprintf(f, "usual %s %d\n", g->tid, g->usual);
    if(g->frostok) fprintf(f, "frost120 %s\n", g->tid);
    if(g->fhint[0]) fprintf(f, "frostat %s %llx %llx\n", g->tid, (unsigned long long)g->fhint[0], (unsigned long long)g->fhint[1]);
    if(g->fgok) fprintf(f, "fgok %s %d\n", g->tid, g->fgok);
    if(g->hzok) fprintf(f, "hzok %s\n", g->tid);
    else if(g->hzbad) fprintf(f, "hzbad %s\n", g->tid);
    if(g->fg) fprintf(f, "between %s\n", g->tid);
    if(g->fg && g->nat) fprintf(f, "native %s %d\n", g->tid, g->nat);
    if(g->fgx) fprintf(f, "went %s\n", g->tid);
    if(g->room.st) {
      fprintf(f, "room %s %d %d %llu %llu %s %d", g->tid, g->room.st, g->room.kind, (unsigned long long)g->room.size, (unsigned long long)g->room.cut, g->room.ver[0] ? g->room.ver : "-", g->room.n);
      for(int k = 0; k < g->room.n; k++) fprintf(f, " %x", g->room.at[k]);
      fputc('\n', f);
    }
    if(g->frost.vt) fprintf(f, "frost4 %s %llx %llx %d %llx %llx %llx %llx %d %d %d %d %d\n", g->tid, (unsigned long long)g->frost.vt, (unsigned long long)g->frost.maker, g->frost.n, (unsigned long long)g->frost.slot[0], (unsigned long long)g->frost.slot[1], (unsigned long long)g->frost.slot[2], (unsigned long long)g->frost.slot[3], g->frost.max, g->frost.force, g->frost.whole, g->frost.var, g->frost.tick);
    if(g->sixty.vt) { fprintf(f, "sixty %s %llx %llx", g->tid, (unsigned long long)g->sixty.vt, (unsigned long long)g->sixty.slot); for(int k = 0; k < 5; k++) fprintf(f, " %llx", (unsigned long long)g->sixty.at[k]); fprintf(f, "\n"); }
    if(g->tempo) fprintf(f, "tempo %s %d\n", g->tid, g->tempo_st);
    if(g->keep.n) { fprintf(f, "keep %s %d", g->tid, g->keep.n); for(int k = 0; k < g->keep.n; k++) fprintf(f, " %d:%x:%x", g->keep.v[k].kind, g->keep.v[k].slot, g->keep.v[k].off); fputc('\n', f); }
    if(g->base) fprintf(f, "base %s %d\n", g->tid, g->base);
    if(g->ran) fprintf(f, "ran %s\n", g->tid);
    if(g->slow && !known_freeze(g->tid)) fprintf(f, "slow %s\n", g->tid);          /* what can freeze is known anyway */
    if(g->stuck) fprintf(f, "stuck %s\n", g->tid);
    if(g->gfx) fprintf(f, "gfx %s %d\n", g->tid, g->gfx);
    if(g->res) fprintf(f, "res %s %d\n", g->tid, g->res);
    if(g->mode || g->hz120 || g->bad || g->engine || g->smooth)
      fprintf(f, "game %s %d 0 %d %d %d %d\n", g->tid, g->mode, g->hz120, g->bad, g->engine, g->smooth);
  }
  int ok = !fflush(f) && !fsync(fileno(f)) && !ferror(f);        /* on the disk before it takes the place of the old one: the console may go off at any moment */
  if(!fclose(f) && ok) rename(t, p);
}

void config_load(void) {
  char p[128], l[320], tid[10]; int a, b, c, d, e, h, i, j, k;
  cfg_path(p, sizeof(p));
  FILE *f = fopen(p, "r");
  if(!f) return;
  careful = 0;
  while(fgets(l, sizeof(l), f)) {
    if(sscanf(l, "autostart %d", &a) == 1) g_autostart = !!a;
    else if(!strncmp(l, "careful 1", 9)) careful = 1;
    else if(sscanf(l, "boot %d", &a) == 1) g_boot = !!a;
    else if(sscanf(l, "all %d", &a) == 1) g_all = !!a;
    else if(sscanf(l, "notices %d", &a) == 1) g_notices = !!a;
    else if(sscanf(l, "hz %d", &a) == 1) g_hz = !!a;
    else if(sscanf(l, "loose %d", &a) == 1) g_loose = !!a;
    else if(sscanf(l, "vrr %d", &a) == 1) g_vrr = !!a;
    else if(sscanf(l, "media %d", &a) == 1) g_media = !!a;
    else if(sscanf(l, "ui %d", &a) == 1) g_ui = a > 0 && a < 10000000 ? a : 0;
    else if(sscanf(l, "hzok %9s", tid) == 1) { game_t *g = game_get(tid, 1); if(g) g->hzok = 1; }
    else if(sscanf(l, "counter %d %d %d %d %d %d %d %d %d", &a, &b, &c, &d, &e, &h, &i, &j, &k) == 9) { g_bar.fps = !!i; g_bar.fcolor = j >= 0 && j < 6 ? j : 0; g_bar.fsize = k & 3; g_bar.on = !!a; g_bar.temp = b & 3; g_bar.pos = c & 3; g_bar.color = d >= 0 && d < 6 ? d : 0; g_bar.size = e & 3; g_bar.back = !!h; }
    else if(sscanf(l, "version %15s", g_was) == 1) ;
    else if(sscanf(l, "hzbad %9s", tid) == 1) { game_t *g = game_get(tid, 1); if(g) g->hzbad = 1; }
    else if(!strncmp(l, "frostat ", 8)) { unsigned long long x = 0, y = 0; if(sscanf(l, "frostat %9s %llx %llx", tid, &x, &y) == 3) { game_t *g = game_get(tid, 1); if(g) { g->fhint[0] = x; g->fhint[1] = y; } } }
    else if(sscanf(l, "frost120 %9s", tid) == 1) { game_t *g = game_get(tid, 1); if(g) g->frostok = 1; }
    else if(sscanf(l, "fgok %9s %d", tid, &a) == 2) { game_t *g = game_get(tid, 1); if(g) g->fgok = a == 1 || a == 2 ? a : 0; }
    else if(sscanf(l, "usual %9s %d", tid, &a) == 2) { game_t *g = game_get(tid, 1); if(g && a > 0 && a < 1000) g->usual = a; }
    else if(sscanf(l, "played %9s %d", tid, &a) == 2) { game_t *g = game_get(tid, 1); if(g && a > 0) { g->last = a; if(a > g_plays) g_plays = a; } }
    else if(sscanf(l, "met %9s", tid) == 1) { game_t *g = game_get(tid, 1); if(g) g->met = 1; }
    else if(sscanf(l, "between %9s", tid) == 1) { game_t *g = game_get(tid, 1); if(g) g->fg = 1; }
    else if(sscanf(l, "native %9s %d", tid, &a) == 2) { game_t *g = game_get(tid, 1); if(g) g->nat = a == 1 || a == 2 ? a : 0; }
    else if(sscanf(l, "went %9s", tid) == 1) { game_t *g = game_get(tid, 1); if(g) g->fgx = 1; }
    else if(!strncmp(l, "room ", 5)) {
      room_t r; memset(&r, 0, sizeof(r)); unsigned long long x, y; int at = 0, u;
      if(sscanf(l, "room %9s %d %d %llu %llu %23s %d%n", tid, &r.st, &r.kind, &x, &y, r.ver, &r.n, &at) != 7 || r.st < 1 || r.st > ROOM_OPEN || r.n < 0 || r.n > ROOM_AT) continue;
      r.size = x; r.cut = y; int k = 0; for(; k < r.n && sscanf(l + at, " %x%n", &r.at[k], &u) == 1; k++) at += u;
      game_t *g = game_get(tid, 1); if(!g) continue;
      if(k == r.n) g->room = r; else g->room.st = ROOM_NEVER;
      /* it was running with it for the first time and nobody saw how that ended: the console went off, or this program did */
      if(r.st == ROOM_OPEN) { g->room.st = ROOM_NEVER; plat_log("%s: how its first start with less memory ended is not known: gets all of it again, not done again", tid); }
    }
    else if(!strncmp(l, "frost4 ", 7)) {               /* "frost", "frostbite" and "frost3", up to 0.56, are not used any more */
      unsigned long long vt, mk, q[4]; frost_t h; game_t *g; int ok; memset(&h, 0, sizeof(h));
      ok = sscanf(l, "frost4 %9s %llx %llx %d %llx %llx %llx %llx %d %d %d %d %d", tid, &vt, &mk, &h.n, &q[0], &q[1], &q[2], &q[3], &h.max, &h.force, &h.whole, &h.var, &h.tick) == 13 && mk && mk < 1ull << 30 && !(vt & 7) && vt && vt < 1ull << 30 && h.n > 0 && h.n <= SLOTS && h.max >= 8 && h.max < 0x400 && h.force >= 8 && h.force < 0x400 && !((h.max | h.force) & 3) && h.var < 0x400 && h.tick < 0x400;
      for(int k = 0; ok && k < 4; k++) { ok = !(q[k] & 7) && q[k] < 1ull << 30; h.slot[k] = q[k]; }
      if(ok && (g = game_get(tid, 1))) { h.vt = vt; h.maker = mk; g->frost = h; }
    }
    else if(!strncmp(l, "sixty ", 6)) {
      unsigned long long q[7]; game_t *g; int ok = sscanf(l, "sixty %9s %llx %llx %llx %llx %llx %llx %llx", tid, &q[0], &q[1], &q[2], &q[3], &q[4], &q[5], &q[6]) == 8 && q[0] && !((q[0] | q[1]) & 7);
      for(int k = 0; ok && k < 7; k++) ok = q[k] < 1ull << 30;
      if(ok && (g = game_get(tid, 1))) { g->sixty.vt = q[0]; g->sixty.slot = q[1]; for(int k = 0; k < 5; k++) g->sixty.at[k] = q[k + 2]; }
    }
    else if(sscanf(l, "tempo %9s %d", tid, &a) == 2) { game_t *g = game_get(tid, 1); if(g) { g->tempo = 1; g->tempo_st = a == PS_TRY ? PS_CLOSED : a > PS_NONE && a <= PS_HELD ? a : PS_NONE; } }       /* nobody saw how a trial ended: not done again */
    else if(!strncmp(l, "keep ", 5)) {
      keep_t h; int at = 0, u; memset(&h, 0, sizeof(h)); if(sscanf(l, "keep %9s %d%n", tid, &h.n, &at) != 2 || h.n < 1 || h.n > 2 * TEMPO_NUM) continue;
      int k = 0; for(; k < h.n && sscanf(l + at, " %d:%x:%x%n", &h.v[k].kind, &h.v[k].slot, &h.v[k].off, &u) == 3; k++) { at += u; if(!tempo_kind_ok(h.v[k].kind) || (h.v[k].slot & 7) || (h.v[k].off & 3) || h.v[k].slot >= 1u << 30 || h.v[k].off >= 1u << 30) break; }
      game_t *g = game_get(tid, 1); if(g && k == h.n) g->keep = h;
    }
    else if(sscanf(l, "base %9s %d", tid, &a) == 2) { game_t *g = game_get(tid, 1); if(g) g->base = a == 1 || a == 2 ? a : 0; }
    else if(sscanf(l, "ran %9s", tid) == 1) { game_t *g = game_get(tid, 1); if(g) { g->ran = 1; g->slow = known_freeze(tid) ? 2 : 0; } }
    else if(sscanf(l, "stuck %9s", tid) == 1) { game_t *g = game_get(tid, 1); if(g) g->stuck = 1; }
    else if(sscanf(l, "slow %9s", tid) == 1) { game_t *g = game_get(tid, 1); if(g && !g->slow) g->slow = known_freeze(tid) ? 2 : 1; }
    else if(sscanf(l, "gfx %9s %d", tid, &a) == 2) { game_t *g = game_get(tid, 1); if(g) { g->gfx = a & 13; if(a & 2) g->res = 125; } }        /* 2 = "full resolution", up to 0.19 */
    else if(sscanf(l, "res %9s %d", tid, &a) == 2) { game_t *g = game_get(tid, 1); if(g && a >= 50 && a <= 150 && a != 100) g->res = a; }
    else if(sscanf(l, "lang %3[a-z]", g_lang) == 1) { if(strcmp(say()->code, g_lang)) g_lang[0] = 0; }
    else if(e = h = 0, sscanf(l, "game %9s %d %d %d %d %d %d", tid, &a, &b, &c, &d, &e, &h) >= 5) {
      game_t *g = game_get(tid, 1);
      if(!g) continue;
      g->mode = a >= 0 && a <= 2 ? a : 0; g->hz120 = c > 0 && c <= 2 ? c : 0; g->bad = d < 0 ? 0 : d; g->smooth = h == 2 ? 2 : 0; g->engine = e > 0 && e <= ENG_UNITY ? e : 0;
      (void)b;                                 /* no longer used */
    }
  }
  fclose(f);
}
