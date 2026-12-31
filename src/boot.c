/* SPDX-License-Identifier: GPL-3.0-or-later
 * Started by itself after each jailbreak. A restart of the console ends every
 * payload, and no payload can change that; but Payload Manager (by itsPLK, port
 * 8084) starts a list of them when it is started, and most people have it start
 * with their jailbreak. This asks it, over its own web interface, to keep a copy
 * of this file and to add it at the end of that list. Its folders are never
 * touched, as its author asks for. Whoever takes it out of the list there has
 * the last word: it is not put back. */
#include <arpa/inet.h>
#include <netinet/in.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
#include "boot.h"
#include "game.h"
#include "lang.h"
#include "main.h"
#include "plat.h"
#include "update.h"

/* This program as a file. The one inside has none of its own: it is what is kept, and it does all the rest. */
#ifdef SELF
__asm__(".section .rodata,\"a\"\n.balign 16\nself_elf:\n.incbin \"" SELF "\"\nself_end:\n.byte 0\n.previous\n");
extern const uint8_t self_elf[], self_end[];
#define SELF_LEN ((size_t)(self_end - self_elf))
#else
static const uint8_t self_elf[1];
#define SELF_LEN ((size_t)0)
#endif

#define NAME "v0idFPS.elf"
#define LIST 4096
#define PAUSE "!3000"                /* what comes before it in the list may still be starting */
int g_boot = 1, g_boot_state;

/* One request, to this same console only. The answer's body, to be freed, or NULL. */
static char *ask(const char *method, const char *path, const void *body, size_t n, int *status) {
  int s = socket(AF_INET, SOCK_STREAM, 0); struct sockaddr_in a = {0}; struct timeval tv = {20, 0}; char h[512]; char *r = NULL; size_t len = 0, cap = 0; int ok = 0;
  *status = 0; if(s < 0) return NULL;
  a.sin_family = AF_INET; a.sin_port = htons((uint16_t)(getenv("VF_MANAGER") ? atoi(getenv("VF_MANAGER")) : 8084)); a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv)); setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
  int k = snprintf(h, sizeof(h), "%s %s HTTP/1.1\r\nHost: 127.0.0.1:8084\r\nX-PLDMGR-Request: 1\r\nContent-Type: %s\r\nContent-Length: %zu\r\nConnection: close\r\n\r\n",
    method, path, n && *(const char *)body == '{' ? "application/json" : "application/octet-stream", n);
  if(!connect(s, (struct sockaddr *)&a, sizeof(a)) && send(s, h, (size_t)k, 0) == k) {
    const char *p = body; size_t left = n; while(left) { ssize_t w = send(s, p, left, 0); if(w <= 0) break; p += w; left -= (size_t)w; }
    if(!left) for(;;) {
      if(len + 65536 > cap) { cap = len + 131072; char *m = cap > (4u << 20) ? NULL : realloc(r, cap); if(!m) break; r = m; }
      ssize_t w = recv(s, r + len, cap - len - 1, 0); if(w < 0) break;
      if(!w) { ok = 1; break; }
      len += (size_t)w;
    }
  }
  close(s);
  if(!r) return NULL;
  r[len] = 0; char *b = strstr(r, "\r\n\r\n");
  if(!ok || !b || sscanf(r, "HTTP/1.%*d %d", status) != 1) { free(r); return NULL; }
  memmove(r, b + 4, len - (size_t)(b + 4 - r) + 1);
  return r;
}

/* The text after "key":" up to its end. Only the plainest escapes; with others it is left alone. */
static int text_of(const char *p, const char *end, const char *key, char *out, size_t n) {
  char k[40]; size_t i = 0; snprintf(k, sizeof(k), "\"%s\"", key);
  p = strstr(p, k); if(!p || (end && p >= end)) return 0;
  p += strlen(k); while(*p == ' ' || *p == ':' || *p == '\n') p++;
  if(*p++ != '"') return 0;
  for(; *p && *p != '"'; p++) {
    if(*p == '\\') { p++; if(*p != '/' && *p != '"' && *p != '\\') return 0; }
    if(i + 1 >= n) return 0;
    out[i++] = *p;
  }
  out[i] = 0; return *p == '"';
}

/* What the manager calls the copy of this file, from its list of what it keeps. */
static int slot_of(const char *all, char *slot, size_t n) {
  char f[256];
  for(const char *p = all; (p = strstr(p, "\"slot\"")); p += 6) {
    const char *e = strstr(p + 6, "\"slot\"");
    if(text_of(p, e, "filename", f, sizeof(f)) && !strcmp(f, NAME) && text_of(p, e, "slot", slot, n) && *slot && !strpbrk(slot, ",\r\n")) return 1;
  }
  return 0;
}

static const char *entry(const char *list, const char *what, size_t *len) {         /* an entry that is what, or has it inside with len = NULL */
  for(const char *p = list; *p;) {
    size_t k = strcspn(p, ",");
    if(len) { if(k == strlen(what) && !memcmp(p, what, k)) { *len = k; return p; } }
    else if(*p != '!') for(size_t i = 0; i + strlen(what) <= k; i++) if(!strncasecmp(p + i, what, strlen(what))) return p;
    p += k; if(*p) p++;
  }
  return NULL;
}

static int save_list(const char *list, int on) {
  char b[2 * LIST + 64]; int st; size_t n = 0; static const char k[] = "{\"AUTOLOAD_LIST\":\"";
  memcpy(b, k, sizeof(k) - 1); n = sizeof(k) - 1;
  for(const char *p = list; *p; p++) { if(*p == '"' || *p == '\\') b[n++] = '\\'; b[n++] = *p; }
  n += (size_t)snprintf(b + n, sizeof(b) - n, on ? "\",\"AUTOLOAD_ENABLED\":true}" : "\"}");
  char *r = ask("POST", "/set_config", b, n, &st); free(r);
  return st == 200;
}

static void note_path(char *p, size_t n) { snprintf(p, n, "%s/data/VoidFPS/boot.txt", plat_root()); }
static int noted(char sha[65], char slot[128]) {
  char p[256]; note_path(p, sizeof(p)); FILE *f = fopen(p, "r"); if(!f) return 0;
  int k = fscanf(f, "%64s %127s", sha, slot); fclose(f); return k == 2;
}
static void note_down(const char *sha, const char *slot) {
  char p[256], q[272]; note_path(p, sizeof(p)); snprintf(q, sizeof(q), "%s.new", p);
  if(!sha) { unlink(p); return; }
  FILE *f = fopen(q, "w"); if(!f) return;
  int ok = fprintf(f, "%s %s\n", sha, slot) > 0; if(!fclose(f) && ok) rename(q, p);
}

static int is_true(const char *cfg, const char *key) { const char *p = strstr(cfg, key); if(!p) return 0; p += strlen(key); while(*p == '"' || *p == ':' || *p == ' ') p++; return !strncmp(p, "true", 4); }

static int put(char *cfg, char *list, int had, char *sha, char *slot, int *new_) {
  int st; size_t k; char now[65] = "", *all, *r, out[LIST]; const char *at;
  int on = is_true(cfg, "AUTOLOAD_ENABLED");
  if(had && !entry(list, slot, &k)) { note_down(NULL, NULL); return BOOT_TAKEN; }              /* its owner took it out over there */
  if(!had && (entry(list, "v0idfps", NULL) || entry(list, "voidfps", NULL))) { plat_log("start by itself: a copy is in the list already, put there by its owner"); return BOOT_ON; }
  if(!had && !on && *list) return BOOT_LISTOFF;             /* turning it on would start all the others as well: not for us to decide */
  if(SELF_LEN) {
    sha256(self_elf, SELF_LEN, now);
    if(!had || strcmp(now, sha)) {
      r = ask("POST", "/manage:upload?filename=" NAME "&mode=replace", self_elf, SELF_LEN, &st); free(r);
      if(st != 200) { plat_log("start by itself: the file was not taken (%d)", st); return BOOT_FAIL; }
      if(!(all = ask("GET", "/list_payloads", NULL, 0, &st))) return BOOT_FAIL;
      int found = st == 200 && slot_of(all, slot, 128); free(all);
      if(!found) { plat_log("start by itself: the file is not in its list of files"); return BOOT_FAIL; }
      if(had) { note_down(now, slot); plat_log("start by itself: the kept copy is %s now", VERSION); }
    }
  } else if(!had) return BOOT_FAIL;
  if(had) return on ? BOOT_ON : BOOT_LISTOFF;
  if(!entry(list, slot, &k)) {
    /* at the end, but in front of a loader: that one takes the place of the loader that starts all this */
    size_t n = strlen(list), s = strlen(slot); if(n + s + 2 * sizeof(PAUSE) + 4 >= sizeof(out)) return BOOT_FAIL;
    if((at = entry(list, "elfldr", NULL))) snprintf(out, sizeof(out), "%.*s%s," PAUSE ",%s", (int)(at - list), list, slot, at);
    else snprintf(out, sizeof(out), "%s%s%s", list, n ? "," PAUSE "," : "", slot);
    if(!save_list(out, !on)) { plat_log("start by itself: the list could not be changed"); return BOOT_FAIL; }
    *new_ = 1;
  }
  note_down(now, slot);
  return BOOT_ON;
}

static int take_out(char *list, const char *slot) {
  size_t k; const char *at = entry(list, slot, &k); char out[LIST];
  if(at) {
    const char *from = at, *to = at + k; size_t p = sizeof(PAUSE) - 1;
    if(*to == ',') to++;
    /* the pause that came with it as well */
    if((size_t)(from - list) >= p + 1 && !memcmp(from - p - 1, PAUSE ",", p + 1) && ((size_t)(from - list) == p + 1 || from[-(long)p - 2] == ',') && !*to) from -= p + 1;
    else if(!strncmp(to, PAUSE, p) && (to[p] == ',' || !to[p])) to += p + (to[p] == ',');
    size_t n = (size_t)(from - list); if(n && !*to) n--;
    snprintf(out, sizeof(out), "%.*s%s", (int)n, list, to);
    if(!save_list(out, 0)) return 0;
  }
  note_down(NULL, NULL); return 1;
}

static int once(void) {
  static pthread_mutex_t one = PTHREAD_MUTEX_INITIALIZER; char sha[65] = "", slot[128] = "", list[LIST]; int st, new_ = 0, res;
  pthread_mutex_lock(&one);
  int want = g_boot, had = noted(sha, slot);
  if(!want && !had) { pthread_mutex_unlock(&one); return g_boot_state = BOOT_OFF; }
  char *cfg = ask("GET", "/get_config", NULL, 0, &st);
  if(!cfg || st != 200) res = BOOT_NONE;
  else if(!text_of(cfg, NULL, "AUTOLOAD_LIST", list, sizeof(list))) { res = BOOT_FAIL; plat_log("start by itself: its list has a form that is not known"); }
  else if(want) res = put(cfg, list, had, sha, slot, &new_);
  else res = take_out(list, slot) ? BOOT_OFF : BOOT_FAIL;
  free(cfg);
  if(res == BOOT_TAKEN) { app_lock(); g_boot = 0; config_save(); app_unlock(); plat_log("start by itself: taken out of the list in Payload Manager, so it stays out"); res = BOOT_OFF; }
  if(res != g_boot_state || new_) {
    static const char *const t[] = {"off", "Payload Manager starts it from now on", "Payload Manager is not running", "Payload Manager has its own automatic start turned off", "it did not work"};
    plat_log("start by itself: %s", t[res]);
  }
  if(new_) plat_notify("v0idFPS: %s \xe2\x9c\x93", say()->boot);
  g_boot_state = res;
  pthread_mutex_unlock(&one);
  return res;
}

static void *work(void *p) {
  /* it may be started a moment after this program */
  for(int i = 0; i < (p ? 1 : 4); i++) { if(!p) usleep(getenv("VF_GOOD") ? 300000 : i ? 20000000 : 8000000); if(once() != BOOT_NONE) break; }
  return NULL;
}
void boot_check(int now) {
#ifndef LAB
  pthread_t th; if(!pthread_create(&th, NULL, work, now ? &g_boot : NULL)) pthread_detach(th);
#else
  (void)now; (void)work;             /* never the one that opens games to the network */
#endif
}
