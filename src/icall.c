/* SPDX-License-Identifier: GPL-3.0-or-later
 * Asks Unity itself where it keeps the step of its movement clock. The engine
 * carries a list of the functions that scripts can call, by name. The one that
 * reads the step is a few instructions long: following them gives the place.
 * Everything here only reads. */
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "unity.h"
#define CHUNK (256 * 1024)
#define PRE "UnityEngine.Time::"
#define NAME PRE "get_fixedDeltaTime"
#define SETTER PRE "set_fixedDeltaTime"

static vma_t v[4096];
static uint8_t b[CHUNK + 128];               /* the longest read is CHUNK + 96 */
static uint64_t engine_at;           /* where the engine is, if not in the program itself */
static int nv, pid, learned = -1;    /* on which side of its name a function stands, in this game */

/* A game that runs loses pictures while its memory is read without a pause: seen on a console, 60 became 42 to 54 for as long as that took. So
 * every megabyte is followed by a rest as long as reading it took. */
static uint64_t rest_from; static size_t rest_n;
static void rest(size_t n) {
  uint64_t now = plat_ms(), took;
  if(!n || now - rest_from > 1000) { rest_from = now; rest_n = n; return; }
  if((rest_n += n) < (1u << 20)) return;
  took = now - rest_from; usleep((useconds_t)(took > 50 ? 50 : took) * 1000 + 200); rest_from = plat_ms(); rest_n = 0;
}

static uint64_t rd8(uint64_t a) { uint64_t x = 0; return plat_read(pid, a, &x, 8) ? 0 : x; }
static int prot(uint64_t a) { for(int i = 0; i < nv; i++) if(a >= v[i].start && a < v[i].end) return v[i].prot; return 0; }

/* the next place of what[n] from *pos, in segments whose protection has all of
 * must and none of mustnt */
static uint64_t seek(const void *what, size_t n, int must, int mustnt, size_t align, uint64_t *pos) {
  for(int i = 0; i < nv; i++) {
    if((v[i].prot & must) != must || (v[i].prot & mustnt) || v[i].end <= *pos) continue;
    for(uint64_t a = v[i].start; a < v[i].end; a += CHUNK) {
      if(a + CHUNK <= *pos) continue;
      size_t len = v[i].end - a > CHUNK + n - 1 ? CHUNK + n - 1 : v[i].end - a;
      if(len < n || plat_read(pid, a, b, len)) continue;
      rest(len);
      for(const uint8_t *p = b, *e = b + len - n + 1; p < e && (p = memchr(p, *(const uint8_t *)what, (size_t)(e - p))); p++) {
        uint64_t at = a + (uint64_t)(p - b);
        if(at >= *pos && !(at % align) && !memcmp(p, what, n)) { *pos = at + 1; return at; }
      }
    }
  }
  return 0;
}

static int is_time_name(uint64_t p) {
  char s[sizeof(PRE)] = "";
  return p && !plat_read(pid, p, s, sizeof(PRE) - 1) && !memcmp(s, PRE, sizeof(PRE) - 1);
}

static int is_name(uint64_t p) {               /* "Some.Class::function", of any class */
  char s[96] = "";
  if(!p || (prot(p) & P_X) || plat_read(pid, p, s, sizeof(s) - 1) || *s < 'A' || *s > 'z') return 0;
  for(const char *q = s; *q > ' ' && *q < 127; q++) if(*q == ':' && q[1] == ':') return q > s;
  return 0;
}
static uint64_t whole_n, whole_names, whole_fns;               /* the lists of all classes together, side by side */

/* The length of one instruction, of the kinds that begin such functions, and
 * where in it a distance from the instruction itself is (0 = nowhere). */
static int length(const uint8_t *c, int *dist) {
  const uint8_t *p = c; int op, w = 0; *dist = 0;
  if(*p == 0x66 || *p == 0xf3 || *p == 0xf2) p++;
  if((*p & 0xf0) == 0x40) { w = *p & 8; p++; }
  if(*p == 0xc5) { p += 2; op = 0xf00 | *p++; }
  else if(*p == 0xc4) { op = (p[1] & 31) == 1 ? 0xf00 | p[3] : (p[1] & 31) == 3 && (p[3] == 0x4a || p[3] == 0x0a) ? 0x3a00 | p[3] : -1; p += 4; }
  else if(*p == 0x0f) { op = 0xf00 | p[1]; p += 2; }
  else op = *p++;
  if(op >= 0x50 && op < 0x60) return (int)(p - c);
  if(op == 0x90 || op == 0xf77) return (int)(p - c);
  if(op >= 0xb8 && op < 0xc0) return (int)(p - c) + (w ? 8 : 4);
  static const short with[] = {0x01, 0x03, 0x29, 0x2b, 0x31, 0x33, 0x39, 0x3b, 0x85, 0x89, 0x8b, 0x8d, 0x81, 0x83, 0xc7, 0xf10, 0xf11, 0xf28, 0xf29,
    0xf2e, 0xf2f, 0xf14, 0xf2a, 0xf2c, 0xf2d, 0xf51, 0xf54, 0xf55, 0xf56, 0xf57, 0xf5b, 0xfc2, 0xfc6, 0x3a4a, 0x3a0a, 0xf58, 0xf59, 0xf5a, 0xf5c, 0xf5d, 0xf5e, 0xf5f, 0xf6e, 0xf6f, 0xf7e, 0xf7f, 0xfef};
  int ok = (op & 0xff0) == 0xf40; for(size_t i = 0; i < sizeof(with) / sizeof(*with); i++) ok |= with[i] == op;
  if(!ok) return 0;
  int mod = *p >> 6, rm = *p & 7; p++;
  if(mod != 3) {
    if(rm == 4) { int sib = *p++; if(!mod && (sib & 7) == 5) p += 4; }
    else if(rm == 5 && !mod) { *dist = (int)(p - c); p += 4; }
    if(mod == 1) p++;
    if(mod == 2) p += 4;
  }
  if(op == 0x83 || op == 0xfc2 || op == 0xfc6 || op >= 0x3a00) p++;             /* a compare, a choice between two: one byte more */
  if(op == 0x81 || op == 0xc7) p += 4;
  return (int)(p - c);
}

/* By its bytes alone: a function that only loads a number and returns. */
static int loads(uint64_t fn) {
  uint8_t c[40]; int load = 0;
  if(plat_read(pid, fn, c, sizeof(c))) return 0;
  for(int i = 0; i < 28; i++) {
    if((c[i] == 0xfa || c[i] == 0xfb || c[i] == 0x0f) && c[i + 1] == 0x10) load = 1;
    if((c[i] == 0xfa || c[i] == 0xfb || c[i] == 0x0f) && c[i + 1] == 0x11) return 0;
    if(c[i] == 0xc3 && load) return 1;
  }
  return 0;
}
/* Whether it gives a number to who calls it: 1 = it only loads it, 2 = it works it out, as newer versions do, which keep the step as a count of
 * tiny parts of a second; 0 = it does something else, like one that sets it. */
static int gives(uint64_t fn) {
  uint8_t c[128]; int load = 0, conv = 0, dist;
  if(plat_read(pid, fn, c, sizeof(c))) return 0;
  for(int i = 0; i < 100;) {
    const uint8_t *p = c + i; int op, k;
    if(*p == 0xc3) return conv ? 2 : load;
    if(*p == 0xe8) { i += 5; continue; }
    if(!(k = length(p, &dist))) return loads(fn);         /* not known here */
    i += k;
    if(*p == 0x66 || *p == 0xf3 || *p == 0xf2) p++;
    if((*p & 0xf0) == 0x40) p++;
    if(*p == 0xc5) { p += 2; op = 0xf00 | *p++; } else if(*p == 0xc4) { op = (p[1] & 31) == 1 ? 0xf00 | p[3] : 0; p += 4; } else if(*p == 0x0f) { op = 0xf00 | p[1]; p += 2; } else op = *p++;
    int mem = *p >> 6 != 3;
    if((mem && (op == 0xf11 || op == 0xf29 || op == 0x89 || op == 0xc7)) || op == 0xf2c || op == 0xf2d) return 0;
    if(op == 0xf10 && mem) load = 1;
    if(op == 0xf2a || op == 0xf6e) conv = 1;
  }
  return 0;
}
static int name_is(uint64_t p, const char *what) { char t[64] = ""; size_t n = strlen(what); return p && n < sizeof(t) && !plat_read(pid, p, t, n) && !memcmp(t, what, n); }

/* Nothing that could be a function right before a list of n of them, nor right behind: then which one is which is certain, whatever they look like.
 * In newer versions the one that reads the step works it out of whole numbers, and is not a plain load any more. */
static int exact(uint64_t f, uint64_t n) { return !(prot(rd8(f - 8)) & P_X) && !(prot(rd8(f + n * 8)) & P_X); }

/* names[] and functions[] lie side by side, but other pointers may stand
 * between the two. One place too early gives the neighbour of each function:
 * the one that reads the step must only load, the one that sets it must not. */
static uint64_t by_table(uint64_t name, int set) {
  uint64_t pos = 0, at;
  while((at = seek(&name, 8, P_R, P_X, 8, &pos))) {
    uint64_t first = at, end = at + 8;
    while(at - first < 4096 && is_time_name(rd8(first - 8))) first -= 8;
    while(end - at < 4096 && is_time_name(rd8(end))) end += 8;
    uint64_t n = (end - first) / 8, k = (at - first) / 8;
    int before = name_is(rd8(at - 8), NAME), after = name_is(rd8(at + 8), SETTER);
    plat_log("  in a list of %d names", (int)n);
    for(int side = 0; side < 2; side++) for(int gap = 0; gap <= 256; gap += 8) {
      uint64_t f = side ? first - n * 8 - (uint64_t)gap : end + (uint64_t)gap, i = 0;
      while(i < n && prot(rd8(f + i * 8)) & P_X) i++;
      if(i < n) continue;
      uint64_t me = rd8(f + k * 8);
      if(!(exact(f, n) && n > 1) && (set ? gives(me) || (before && !gives(rd8(f + k * 8 - 8))) : !gives(me) || (after && gives(rd8(f + k * 8 + 8))))) continue;
      plat_log("  its functions are %s, %d apart", side ? "in front" : "behind", gap);
      return me;
    }
    /* or one list of all classes, and all their functions after it or before it */
    uint64_t a = first, z = end;
    while(at - a < 65536 && is_name(rd8(a - 8))) a -= 8;
    while(z - at < 65536 && is_name(rd8(z))) z += 8;
    uint64_t all = (z - a) / 8, me = (at - a) / 8;
    if(all > n) for(int side = 0; side < 2; side++) for(int gap = 0; gap <= 256; gap += 8) {
      uint64_t f = side ? a - all * 8 - (uint64_t)gap : z + (uint64_t)gap, i = 0, fn = rd8(f + me * 8); int sure = exact(f, all);
      if(!(prot(fn) & P_X) || (!sure && (!gives(fn)) != set)) continue;
      if(!sure && ((after && gives(rd8(f + me * 8 + 8))) || (before && !gives(rd8(f + me * 8 - 8))))) continue;
      while(i < all && prot(rd8(f + i * 8)) & P_X) i++;
      if(i < all) continue;
      plat_log("  in one list of %d names, its functions are %s, %d apart", (int)all, side ? "in front" : "behind", gap);
      whole_n = all; whole_names = a; whole_fns = f;
      return fn;
    }
    /* or pairs of name and function */
    if((prot(rd8(at + 8)) & P_X) && (!gives(rd8(at + 8))) == set) return rd8(at + 8);
    if(!(prot(rd8(at + 8)) & P_X) && (prot(rd8(at - 8)) & P_X) && (!gives(rd8(at - 8))) == set) return rd8(at - 8);          /* the function first, and this is the last pair */
  }
  return 0;
}

/* The function whose lea stands right in front of (side 0) or right behind
 * (side 1) the lea of this name. */
static uint64_t beside(uint64_t name, int side) {
  for(int i = 0; i < nv; i++) {
    if((v[i].prot & (P_R | P_X)) != (P_R | P_X)) continue;
    for(uint64_t a = v[i].start; a < v[i].end; a += CHUNK) {
      uint64_t from = a > v[i].start + 48 ? a - 48 : v[i].start;
      size_t len = v[i].end - from > CHUNK + 96 ? CHUNK + 96 : v[i].end - from;
      if(len < 32 || plat_read(pid, from, b, len)) continue;
      rest(len);
      for(size_t k = 0; k + 7 <= len; k++) {
        int32_t d; if((b[k] & 0xfb) != 0x48 || b[k + 1] != 0x8d || (b[k + 2] & 0xc7) != 5) continue;
        memcpy(&d, b + k + 3, 4);
        if(from + k + 7 + (uint64_t)(int64_t)d != name) continue;
        for(int s = 7; s < 32; s++) {
          if(!side && (size_t)s > k) break;
          size_t q = side ? k + (size_t)s : k - (size_t)s;
          if(q + 7 > len || (b[q] & 0xfb) != 0x48 || b[q + 1] != 0x8d || (b[q + 2] & 0xc7) != 5) continue;
          memcpy(&d, b + q + 3, 4); uint64_t f = from + q + 7 + (uint64_t)(int64_t)d;
          if((prot(f) & P_X) && f != name && !is_time_name(f)) return f;
        }
      }
    }
  }
  return 0;
}

/* Names handed over one by one, by code. In a row of name, function, name,
 * function ... each name stands between its own function and its neighbour's.
 * Only on the right side does the one that reads load and the one that sets
 * not: that holds for both names together, never for one alone. */
static uint64_t by_code(uint64_t name, int set) {
  const char *o = set ? NAME : SETTER; uint64_t pos = 0, other = seek(o, strlen(o), P_R, 0, 1, &pos), found = 0;
  if(!other) return 0;
  for(int side = 0; side < 2; side++) {
    uint64_t g = beside(set ? other : name, side), s = beside(set ? name : other, side);
    if(!g || !s || !gives(g) || gives(s)) continue;
    if(found) { plat_log("  both sides of its name could be it"); return 0; }
    found = set ? s : g; learned = side;
    plat_log("  handed over by code, its function %s its name", side ? "behind" : "in front of");
  }
  if(!found && !set) {                           /* the other one is not registered next to its name */
    uint64_t l = beside(name, 0), r = beside(name, 1);
    int x = l && gives(l), y = r && gives(r);
    if(x != y) found = x ? l : r;
  }
  if(!found) plat_log("  handed over by code, but its function was not told apart");
  return found;
}

/* The bytes of the game's code, for looking into a game that does not work. The
 * log is pasted in public places, so only if its owner put an empty file
 * /data/VoidFPS/debug.txt there. */
static void dump(const char *what, uint64_t a) {
  char t[96]; FILE *f; snprintf(t, sizeof(t), "%s/data/VoidFPS/debug.txt", plat_root());
  if(!(f = fopen(t, "rb"))) { plat_log("  %s at 0x%llx", what, (unsigned long long)a); return; }
  fclose(f);
  uint8_t c[64]; char l[140]; static const char hex[] = "0123456789abcdef";
  if(plat_read(pid, a, c, sizeof(c))) return;
  for(int i = 0; i < 64; i++) { l[2 * i] = hex[c[i] >> 4]; l[2 * i + 1] = hex[c[i] & 15]; }
  l[128] = 0; plat_log("  %s 0x%llx: %s", what, (unsigned long long)a, l);
}

/* Follows the few instructions such functions are made of. Registers hold what
 * is known, 0 is unknown. Returns the address of the float it reads. */
static uint64_t follow(uint64_t ip, int *is_double) {
  uint64_t r[16] = {0}, ret[8]; int depth = 0, known[16] = {0};
  for(int steps = 0; steps < 400; steps++) {
    uint8_t c[16]; if(!(prot(ip) & P_X) || plat_read(pid, ip, c, 16)) return 0;
    const uint8_t *p = c; int rex = 0, w = 0, fl = 0, op, vex = 0; int32_t d;
    if(*p == 0x66 || *p == 0xf3 || *p == 0xf2) { fl = *p++; }
    if((*p & 0xf0) == 0x40) { rex = *p++; w = !!(rex & 8); }
    if(*p == 0xc5) { vex = 1; fl = (p[1] & 3) == 2 ? 0xf3 : (p[1] & 3) == 3 ? 0xf2 : 0; rex = p[1] & 0x80 ? 0 : 4; p += 2; op = 0xf00 | *p++; }
    else if(*p == 0x0f) { op = 0xf00 | p[1]; p += 2; }
    else op = *p++;
    if(op == 0xc3) { if(!depth) return 0; ip = ret[--depth]; continue; }
    if(op == 0xe8 || op == 0xe9) {
      memcpy(&d, p, 4); uint64_t next = ip + (uint64_t)(p - c) + 4, to = next + (uint64_t)(int64_t)d;
      if(op == 0xe8) { if(depth < 8) ret[depth++] = next; else return 0; }
      ip = to; continue;
    }
    if(op == 0xeb) { ip += (uint64_t)(p - c) + 1 + (uint64_t)(int64_t)(int8_t)*p; continue; }
    if((op & 0xf0) == 0x70) { ip += (uint64_t)(p - c) + 1; continue; }          /* conditions: straight on */
    if((op & 0xff0) == 0xf80) { ip += (uint64_t)(p - c) + 4; continue; }
    if((op & 0xf8) == 0x50 || (op & 0xf8) == 0x58) { if(op < 0x100) { ip += (uint64_t)(p - c); continue; } }
    if(op == 0x90) { ip += (uint64_t)(p - c); continue; }
    if((op & 0xf8) == 0xb8 && op < 0x100) {
      int g = (op & 7) | (rex & 1) << 3; uint64_t im = 0; memcpy(&im, p, w ? 8 : 4); r[g] = im; known[g] = 1; ip += (uint64_t)(p - c) + (w ? 8 : 4); continue;
    }
    /* the ones with an address byte */
    int mod = *p >> 6, reg = (*p >> 3 & 7) | (rex & 4) << 1, rm = *p & 7; p++;
    uint64_t ea = 0; int ok = 1;
    if(mod != 3) {
      if(rm == 4) {
        int ss = *p >> 6, ix = (*p >> 3 & 7) | (rex & 2) << 2, bs = (*p & 7) | (rex & 1) << 3; int nobase = (*p & 7) == 5 && !mod; p++;
        if(ix != 4) { ok &= known[ix]; ea += r[ix] << ss; }
        if(nobase) { memcpy(&d, p, 4); p += 4; ea += (uint64_t)(int64_t)d; } else { ok &= known[bs]; ea += r[bs]; }
      } else if(rm == 5 && !mod) { memcpy(&d, p, 4); p += 4; ea = (uint64_t)(int64_t)d; rm = -1; }
      else { ok = known[rm | (rex & 1) << 3]; ea = r[rm | (rex & 1) << 3]; }
      if(mod == 1) ea += (uint64_t)(int64_t)(int8_t)*p++;
      if(mod == 2) { memcpy(&d, p, 4); p += 4; ea += (uint64_t)(int64_t)d; }
    }
    int imm = op == 0x83 || op == 0xc1 || op == 0x80 || op == 0xc6 || op == 0x6b ? 1 : op == 0x81 || op == 0xc7 || op == 0x69 ? 4 : 0;
    if((op == 0xf6 || op == 0xf7) && !(reg & 6)) imm = op == 0xf6 ? 1 : 4;
    if(rm == -1 && mod == 0) ea += ip + (uint64_t)(p - c) + (uint64_t)imm;
    int from = (rm & 7) | (rex & 1) << 3;
    if(op == 0x8b) {
      if(mod == 3) { r[reg] = r[from]; known[reg] = known[from]; }
      else { r[reg] = ok ? rd8(ea) : 0; if(!w) r[reg] &= 0xffffffff; known[reg] = ok && r[reg]; }
    } else if(op == 0x8d) { r[reg] = ea; known[reg] = ok; }
    else if(op == 0x89 && mod == 3) { r[from] = r[reg]; known[from] = known[reg]; }
    else if(op == 0x63) { r[reg] = mod == 3 ? (uint64_t)(int64_t)(int32_t)r[from] : 0; known[reg] = mod == 3 && known[from]; }
    else if((op == 0x31 || op == 0x33) && mod == 3) { r[from] = 0; known[from] = from == reg; }
    else if(op == 0xf10 && (fl == 0xf3 || fl == 0xf2) && mod != 3) {
      if(ok && ea > 0x10000 && (prot(ea) & P_W)) { *is_double = fl == 0xf2; return ea; }
    } else if(op == 0x83 && mod == 3 && known[from] && (reg & 7) == 0) r[from] += (uint64_t)(int64_t)(int8_t)*p;
    else if(op == 0x01 || op == 0x03 || op == 0xfaf) known[op == 0x01 ? from : reg] = 0;
    (void)vex;
    ip += (uint64_t)(p - c) + (uint64_t)imm;
  }
  return 0;
}

static void segments(uint64_t base, const vma_t *all, int n) {       /* those of the program itself */
  uint64_t end = base; nv = 0;
  for(int i = 0; i < n; i++) { if(all[i].end <= base) continue; if(all[i].start > end + 0x1000000) break; v[nv++] = all[i]; end = all[i].end; }
}

static uint64_t function(const char *what, int *seen) {
  uint64_t fn = 0, pos = 0, name; *seen = 0;
  while(!fn && *seen < 4 && (name = seek(what, strlen(what), P_R, 0, 1, &pos))) {
    ++*seen; plat_log("the engine's list has %s at 0x%llx", what + sizeof(PRE) - 1, (unsigned long long)name);
    int set = !strcmp(what, SETTER);
    if(!(fn = by_table(name, set))) fn = by_code(name, set);
  }
  return fn;
}

/* Games set the step themselves, some over and over. From now on what they ask
 * for passes through min(step, 1/60) on its way into the engine. */
int unity_hold(int p, uint64_t base, unity_hook_t *h) {
  if(engine_at) base = engine_at;
  static vma_t all[4096];
  int n = plat_vmas(p, all, 4096), seen, dist;
  pid = p; memset(h, 0, sizeof(*h));
  segments(base, all, n);
  uint64_t fn = function(SETTER, &seen);
  if(!fn) { plat_log("  its function was not found (%d)", seen); return 0; }
  dump("setter", fn); dump("      ...", fn + 64);
  uint8_t c[48], out[80], back[80], tail[512]; int from = 0, to = 0;
  if(plat_read(pid, fn, c, sizeof(c)) || !plat_code_open(pid, fn)) return 0;
  /* room at the end of the code, in front of what watch.c uses */
  uint64_t at = 0;
  for(int i = 0; i < nv && !at; i++) if((v[i].prot & P_X) && fn >= v[i].start && fn < v[i].end) at = v[i].end - sizeof(tail);
  if(!at || plat_read(pid, at, tail, sizeof(tail))) return 0;
  /* mov eax,step; vmovd xmm1,eax; vminss xmm0,xmm0,xmm1: no data in the code,
   * which the game itself may not be allowed to read */
  uint8_t min[13] = {0xb8, 0, 0, 0, 0, 0xc5, 0xf9, 0x6e, 0xc8, 0xc5, 0xfa, 0x5d, 0xc1};
  float step = UNITY_STEP; int32_t d; memcpy(min + 1, &step, 4);
  if(memcmp(tail + 32, min, 13)) for(int i = 1; i < 144; i++) if(tail[i] != tail[0] || (tail[0] && tail[0] != 0xcc)) { plat_log("  no room at the end of the code"); return 0; }
  at += 32;
  memcpy(out, min, 13); to = 13;
  while(from < 5) {
    int k = length(c + from, &dist);
    if(!k || to + k > 60) { plat_log("  its beginning is not of a known kind"); return 0; }
    memcpy(out + to, c + from, (size_t)k);
    if(dist) {
      memcpy(&d, c + from + dist, 4);
      int64_t far = (int64_t)(fn + (uint64_t)from) + d - (int64_t)(at + (uint64_t)to);
      if(far > INT32_MAX || far < INT32_MIN) return 0;
      d = (int32_t)far; memcpy(out + to + dist, &d, 4);
    }
    from += k; to += k;
  }
  out[to] = 0xe9; d = (int32_t)(int64_t)(fn + (uint64_t)from - (at + (uint64_t)to + 5)); memcpy(out + to + 1, &d, 4); to += 5;
  if(plat_write_code(pid, at, out, (size_t)to) || plat_read(pid, at, back, (size_t)to) || memcmp(out, back, (size_t)to)) { plat_log("  the code could not be written"); return 0; }
  uint8_t jmp[5] = {0xe9}; d = (int32_t)(int64_t)(at - (fn + 5)); memcpy(jmp + 1, &d, 4);
  memcpy(h->old, c, 5); h->at = fn;
  plat_freeze(pid, 1); int bad = plat_write_code(pid, fn, jmp, 5); plat_freeze(pid, 0);
  if(bad) { h->at = 0; plat_log("  the setter could not be written"); return 0; }
  plat_log("the game can no longer set less than 60 a second");
  return 1;
}

/* Any function of the engine by its full name, where names are handed over by
 * code and the clock's pair has shown on which side. 0 = not sure. */
uint64_t unity_function(int p, uint64_t base, const char *name) {
  static vma_t all[4096]; uint64_t pos = 0, at, fn; char t[96]; size_t n = strlen(name) + 1;
  if((learned < 0 && !whole_n) || n > sizeof(t)) return 0;
  pid = p; segments(engine_at ? engine_at : base, all, plat_vmas(p, all, 4096));
  rest(0); at = seek(name, n, P_R, 0, 1, &pos);
  if(at && whole_n) { for(uint64_t i = 0; i < whole_n; i++) if(rd8(whole_names + i * 8) == at) { fn = rd8(whole_fns + i * 8); return prot(fn) & P_X ? fn : 0; } return 0; }
  if(!at || !(fn = beside(at, learned))) return 0;
  /* a function, not the middle of one: what stands before it is filling or an end */
  uint8_t b4[2]; if((fn & 15) || plat_read(p, fn - 1, b4, 1) || (b4[0] != 0x90 && b4[0] != 0xcc && b4[0] != 0xc3 && b4[0] != 0)) return 0;
  return fn;
}

void unity_release(int p, unity_hook_t *h) {
  if(h->at) { plat_freeze(p, 1); plat_write_code(p, h->at, h->old, 5); plat_freeze(p, 0); }
  h->at = 0;
}

/* The two functions for whoever wants the engine itself to do it. The one that sets is 0 if it was not found. */
static uint64_t getter;
uint64_t unity_getter(void) { return getter; }
uint64_t unity_setter(int p, uint64_t base) {
  static vma_t all[4096]; int seen;
  pid = p; segments(engine_at ? engine_at : base, all, plat_vmas(p, all, 4096)); rest(0);
  uint64_t fn = getter ? function(SETTER, &seen) : 0;
  return fn == getter ? 0 : fn;
}

/* Where the step is, or 0. *is_double: 1 = it is a double; -1 = there is no such list, and there will be none later: it is part of the file. */
uint64_t unity_ask(int p, uint64_t base, int *is_double) {
  static vma_t all[4096];
  int n = plat_vmas(p, all, 4096), seen;
  pid = p; segments(base, all, n); learned = -1; whole_n = getter = engine_at = 0; rest(0);
  uint64_t fn = function(NAME, &seen), lib = seen ? 0 : plat_module(p, "UnityPlayer.prx");
  if(lib) { plat_log("the engine is in a library of its own"); engine_at = lib; segments(lib, all, n); fn = function(NAME, &seen); }
  if(!seen) { plat_log("the engine's list was not found"); *is_double = -1; return 0; }
  if(!fn) { plat_log("  but not its function"); return 0; }
  dump("function", fn); getter = fn;
  for(nv = 0; nv < n; nv++) v[nv] = all[nv];
  uint64_t at = follow(fn, is_double);
  if(!at) {           /* for the log: what it calls */
    uint8_t c[64]; if(!plat_read(pid, fn, c, 64)) for(int i = 0; i < 59; i++) if(c[i] == 0xe8 || c[i] == 0xe9) { int32_t d; memcpy(&d, c + i + 1, 4); uint64_t t = fn + (uint64_t)i + 5 + (uint64_t)(int64_t)d; if(prot(t) & P_X) dump("calls", t); }
    plat_log("  whose steps could not be followed");
  }
  return at;
}
