/* SPDX-License-Identifier: GPL-3.0-or-later
 * Some games hold themselves back in their own code and count time in pictures.
 * No general way helps there, but others have written patches for one version of
 * one game. The owner of the console puts their files (the XML format of
 * illusion0001's PS4-PS5-Game-Patch) into /data/VoidFPS/patches; none come with
 * this program. All of a patch goes in while the game stands still, or nothing. */
#include <ctype.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "patch.h"
#include "plat.h"
#define IMAGE 0x400000ull                  /* where the addresses in the files begin */
#define MOST (4u << 20)
#define PIECE 256
#define MAX_PIECE 4096
typedef struct { uint64_t at; uint16_t n; uint8_t is[PIECE], was[PIECE]; } piece_t;

static char *load(const char *p) {
  FILE *f = fopen(p, "rb"); char *b = f ? malloc(MOST + 1) : NULL; size_t n = b ? fread(b, 1, MOST, f) : 0;
  if(f) fclose(f);
  if(!b) return NULL;
  b[n] = 0;
  for(char *c = b; (c = strstr(c, "<!--"));) { char *e = strstr(c, "-->"); e = e ? e + 3 : b + n; memset(c, ' ', (size_t)(e - c)); }
  return b;
}
/* key="value" between p and end */
static int attr(const char *p, const char *end, const char *key, char *out, size_t cap) {
  size_t k = strlen(key), n = 0;
  for(; p + k + 2 < end; p++) if(isspace((unsigned char)*p) && !strncmp(p + 1, key, k) && p[k + 1] == '=' && p[k + 2] == '"') {
    for(p += k + 3; p < end && *p != '"'; p++) { if(n + 1 >= cap) return 0; out[n++] = *p; }
    out[n] = 0; return p < end;
  }
  return 0;
}
static int has(const char *s, const char *w) { size_t n = strlen(w); for(; *s; s++) if(!strncasecmp(s, w, n)) return 1; return 0; }

/* What one line writes; 0 = not understood */
static int value(const char *type, const char *v, uint8_t *o) {
  char *e; size_t n = strlen(v); int size = !strcmp(type, "byte") ? 1 : !strcmp(type, "bytes16") ? 2 : !strcmp(type, "bytes32") ? 4 : !strcmp(type, "bytes64") ? 8 : 0;
  if(!n) return 0;
  if(size) { unsigned long long x = strtoull(v, &e, 16); if(*e || (size < 8 && x >> (8 * size))) return 0; memcpy(o, &x, (size_t)size); return size; }
  if(!strcmp(type, "float32")) { float f = strtof(v, &e); if(*e) return 0; memcpy(o, &f, 4); return 4; }
  if(!strcmp(type, "float64")) { double f = strtod(v, &e); if(*e) return 0; memcpy(o, &f, 8); return 8; }
  if(!strcmp(type, "utf8") && n <= PIECE) { memcpy(o, v, n); return (int)n; }
  if(!strcmp(type, "utf16") && 2 * n <= PIECE) { for(size_t i = 0; i < n; i++) { if((unsigned char)v[i] > 127) return 0; o[2 * i] = (uint8_t)v[i]; o[2 * i + 1] = 0; } return (int)(2 * n); }
  if(strcmp(type, "bytes")) return 0;                           /* searches: not done */
  if(n % 2 || n / 2 > PIECE) return 0;
  for(size_t i = 0; i < n; i += 2) { char h[3] = {v[i], v[i + 1], 0}; if(!isxdigit((unsigned char)h[0]) || !isxdigit((unsigned char)h[1])) return 0; o[i / 2] = (uint8_t)strtoul(h, NULL, 16); }
  return (int)(n / 2);
}

static int lines(const char *p, const char *end, uint64_t base, piece_t *w) {
  int n = 0; char type[16], a[32], v[2 * PIECE + 8], *e;
  while((p = strstr(p, "<Line")) && p < end) {
    const char *z = strstr(p, "/>"); uint8_t b[PIECE]; int k;
    if(!z || z >= end || !attr(p, z, "Type", type, sizeof(type)) || !attr(p, z, "Address", a, sizeof(a)) || !attr(p, z, "Value", v, sizeof(v))) return 0;
    uint64_t at = strtoull(a, &e, 16);
    if(*e || at < IMAGE || at > IMAGE + (1ull << 30)) return 0;
    if(!(k = value(type, v, b))) { plat_log("  a line of the kind %s is not understood", type); return 0; }
    at = at - IMAGE + base;
    piece_t *l = n ? &w[n - 1] : NULL;
    if(!l || l->at + l->n != at || l->n + k > PIECE) { if(n >= MAX_PIECE) return 0; l = &w[n++]; l->at = at; l->n = 0; }
    memcpy(l->is + l->n, b, (size_t)k); l->n = (uint16_t)(l->n + k); p = z;
  }
  return n;
}

static int put(int pid, const piece_t *w, const uint8_t *b, const vma_t *v, int n) {
  for(int i = 0; i < n; i++) if(w->at >= v[i].start && w->at + w->n <= v[i].end) return v[i].prot & P_X ? plat_write_code(pid, w->at, b, w->n) : plat_write_data(pid, w->at, b, w->n);
  return -1;
}
static int apply(int pid, uint64_t base, piece_t *w, int n) {
  static vma_t v[4096]; int nv = plat_vmas(pid, v, 4096), i, done = 0; uint8_t b[PIECE];
  for(i = 0; i < n; i++) if(!plat_in_module(pid, base, w[i].at) || plat_read(pid, w[i].at, w[i].was, w[i].n)) return 0;
  plat_freeze(pid, 1);
  while(done < n && !put(pid, &w[done], w[done].is, v, nv) && !plat_read(pid, w[done].at, b, w[done].n) && !memcmp(b, w[done].is, w[done].n)) done++;
  if(done < n) for(i = done; i >= 0; i--) put(pid, &w[i], w[i].was, v, nv);
  plat_freeze(pid, 0);
  return done == n;
}

int patch_game(int pid, uint64_t base, const char *tid, const char *ver, char *want, int cap) {
  char dir[200], p[480], id[24], name[160], av[24], elf[40]; int got = PT_NONE; DIR *d;
  snprintf(dir, sizeof(dir), "%s/data/VoidFPS/patches", plat_root()); snprintf(id, sizeof(id), "<ID>%s</ID>", tid); want[0] = 0;
  if(tid[0] != 'C' || !(d = opendir(dir))) return 0;
  for(struct dirent *e; got != PT_ON && got != PT_FAILED && (e = readdir(d));) {
    size_t l = strlen(e->d_name); if(l < 5 || strcasecmp(e->d_name + l - 4, ".xml")) continue;
    snprintf(p, sizeof(p), "%s/%s", dir, e->d_name);
    char *b = load(p); const char *best = NULL, *bend = NULL; int score = 0;
    if(!b) continue;
    if(strstr(b, id)) for(const char *m = b; (m = strstr(m, "<Metadata"));) {
      const char *h = strchr(m, '>'), *z = strstr(m, "</Metadata>");
      if(!h || !z) break;
      if(attr(m, h, "Name", name, sizeof(name)) && attr(m, h, "AppVer", av, sizeof(av)) && (!strcmp(av, "mask") || !av[strspn(av, "0123456789.")]) && attr(m, h, "AppElf", elf, sizeof(elf)) && !strcmp(elf, "eboot.bin")
         && (has(name, "60 fps") || has(name, "60fps")) && !has(name, "120") && !has(name, "menu") && !has(name, "base")) {
        if(!strcmp(av, ver)) { int s = 1 + has(name, "delta"); if(s > score) { score = s; best = m; bend = z; } }
        else if(strcmp(av, "mask") && strcmp(av, want) > 0) snprintf(want, (size_t)cap, "%s", av);
      }
      m = z;
    }
    if(best) {
      piece_t *w = calloc(MAX_PIECE, sizeof(*w)); int n = 0;
      attr(best, strchr(best, '>'), "Name", name, sizeof(name)); snprintf(want, (size_t)cap, "%s", ver);
      plat_log("%s: patch \"%s\" for %s from %s", tid, name, ver, e->d_name);
      got = w && (n = lines(best, bend, base, w)) && apply(pid, base, w, n) ? PT_ON : PT_FAILED;
      plat_log("%s: patch %s, %d places", tid, got == PT_ON ? "applied" : "not possible, nothing changed", n); free(w);
    } else if(want[0]) got = PT_VERSION;
    free(b);
  }
  closedir(d);
  if(got == PT_VERSION) plat_log("%s: there is a patch for version %s, this one is %s", tid, want, ver);
  return got;
}
