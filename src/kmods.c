/* SPDX-License-Identifier: GPL-3.0-or-later
 * The system keeps a list of the libraries of each game, and the only way to it
 * is to read the system's own memory, where one wrong address switches the
 * console off. The SDK goes through the whole list for every question, and it
 * was asked many times a second just while a game starts and changes it.
 *
 * Here the list is read once and kept, each address is looked at before it is
 * used, nothing is read past a page before it has to be, and what has been found
 * once is never looked for again. The layout is that of the SDK (crt/kernel.h). */
#include <stdlib.h>
#include <string.h>
#include "kmods.h"
enum { NEXT = 0, PATH = 8, HANDLE = 40, BASE = 48, SIZE = 56, DYNSEC = 328, HEAD = 64 };
enum { SYMTAB = 40, SYMSIZE = 48, STRTAB = 56, STRSIZE = 64, SEC = 72 };

int kmods_kernel(uint64_t a, size_t n) { return a >> 48 == 0xffff && a >= 0xffff000100000000ull && a < 0xffffffffffff0000ull && n < 1u << 26; }
static int get(kread_t *rd, uint64_t a, void *to, size_t n) { return !kmods_kernel(a, n) || rd(a, to, n) ? -1 : 0; }
static uint64_t u64(const uint8_t *p) { uint64_t v; memcpy(&v, p, 8); return v; }
static void drop(kmod_t *m) { free(m->sym); free(m->str); m->sym = NULL; m->str = NULL; m->symn = m->strn = 0; }
void kmods_forget(kmods_t *k) { for(int i = 0; i < k->n; i++) drop(&k->m[i]); k->n = k->pid = 0; k->first = k->when = 0; }

static int text(kread_t *rd, uint64_t a, char *to, size_t max) {            /* never into the next page before the end of this one */
  size_t n = 0;
  while(n < max) {
    size_t k = 4096 - ((a + n) & 4095); if(k > 128) k = 128;
    if(k > max - n) k = max - n;
    if(get(rd, a + n, to + n, k)) return -1;
    if(memchr(to + n, 0, k)) return 0;
    n += k;
  }
  return -1;
}

int kmods_walk(kmods_t *k, uint64_t head, kread_t *rd) {
  static kmod_t now[KMODS]; char path[1024]; uint8_t o[HEAD]; uint64_t at; int n = 0;
  if((head & 7) || get(rd, head, &at, 8)) return -1;
  while(at) {
    if(n == KMODS || (at & 7) || get(rd, at, o, sizeof(o))) return -1;
    kmod_t *m = &now[n]; memset(m, 0, sizeof(*m)); m->obj = at; m->handle = u64(o + HANDLE); m->base = u64(o + BASE); m->size = u64(o + SIZE);
    if(m->handle >> 32 || m->base & 0xfff || m->base >> 47 || m->size >> 40) return -1;          /* not such a thing: it was taken away meanwhile */
    for(int i = 0; i < n; i++) if(now[i].obj == at) return -1;
    kmod_t *was = NULL; for(int i = 0; i < k->n && !was; i++) if(k->m[i].obj == at && k->m[i].handle == m->handle && k->m[i].base == m->base) was = &k->m[i];
    if(was && was->name[0]) memcpy(m->name, was->name, sizeof(m->name));
    else {
      const char *s = text(rd, u64(o + PATH), path, sizeof(path)) ? NULL : strrchr(path, '/');      /* one without a name is no reason to miss the others */
      if(s && strlen(s + 1) < sizeof(m->name)) strcpy(m->name, s + 1);
    }
    n++; at = u64(o + NEXT);
  }
  for(int i = 0; i < k->n; i++) {                       /* what was read of them stays */
    int j = 0; while(j < n && !(now[j].obj == k->m[i].obj && now[j].handle == k->m[i].handle && now[j].base == k->m[i].base)) j++;
    if(j < n) { now[j].sym = k->m[i].sym; now[j].symn = k->m[i].symn; now[j].str = k->m[i].str; now[j].strn = k->m[i].strn; now[j].bad = k->m[i].bad; }
    else drop(&k->m[i]);
  }
  memcpy(k->m, now, (size_t)n * sizeof(*now)); k->n = n;
  return 0;
}

/* Where a library begins. The first PS4 games are built for one fixed place, 0x400000, and for them the list says 0. Taken as "not loaded",
 * everything that starts from there was left out: such a game was said not to ask for a rate, without having been looked at. */
#define FIXED 0x400000ull
uint64_t kmods_base(const kmod_t *m) { return m->base ? m->base : m->size && (!m->handle || !strcmp(m->name, "eboot.bin")) ? FIXED : 0; }
/* And where it ends. For those it is not written anywhere whether their size counts from 0 or from where they begin: it is the one of the two at
 * which a piece of memory really ends (ends: of all that may be written to), 0 if that is both or none */
uint64_t kmods_top(const kmod_t *m, const uint64_t *ends, int n) {
  if(m->base) return m->base + m->size;
  if(!kmods_base(m) || m->size <= FIXED || m->size & 0x3fff) return 0;
  int a = 0, b = 0; for(int i = 0; i < n; i++) { a |= ends[i] == m->size; b |= ends[i] == FIXED + m->size; }
  return a == b ? 0 : a ? m->size : FIXED + m->size;
}

const kmod_t *kmods_find(const kmods_t *k, const char *name) {
  for(int i = 0; i < k->n; i++) if(k->m[i].name[0] && !strcmp(k->m[i].name, name)) return &k->m[i];
  /* the game itself is always number 0, whatever its file is called: a menu may have started another than eboot.bin */
  if(!strcmp(name, "eboot.bin")) for(int i = 0; i < k->n; i++) if(!k->m[i].handle && k->m[i].size) return &k->m[i];
  return NULL;
}

static int names(kmod_t *m, kread_t *rd) {
  uint8_t o[HEAD], s[SEC]; uint64_t sec;
  if(m->sym) return 0;
  if(m->bad > 3) return -1;
  m->bad++;
  /* still the same one, a moment before the rest of it is used */
  if(get(rd, m->obj, o, sizeof(o)) || u64(o + HANDLE) != m->handle || u64(o + BASE) != m->base || get(rd, m->obj + DYNSEC, &sec, 8) || (sec & 7) || get(rd, sec, s, sizeof(s))) return -1;
  uint64_t a = u64(s + SYMTAB), an = u64(s + SYMSIZE), b = u64(s + STRTAB), bn = u64(s + STRSIZE);
  if(!an || !bn || an > 8u << 20 || bn > 8u << 20) return -1;
  void *x = malloc(an); char *y = malloc(bn + 1);
  if(!x || !y || get(rd, a, x, an) || get(rd, b, y, bn)) { free(x); free(y); return -1; }
  y[bn] = 0; m->sym = x; m->symn = an / 24; m->str = y; m->strn = bn; return 0;
}

uint64_t kmods_symbol(kmods_t *k, const char *lib, const char *nid, kread_t *rd) {
  kmod_t *m = (kmod_t *)kmods_find(k, lib);
  if(!m || names(m, rd)) return 0;
  const uint8_t *e = m->sym;
  for(uint64_t i = 0; i < m->symn; i++, e += 24) {
    uint32_t name; memcpy(&name, e, 4); uint64_t v = u64(e + 8);
    if(v && name < m->strn && !strncmp(nid, m->str + name, 11)) return m->base + v;
  }
  return 0;
}

/* First the debug interface; where it does not write, straight to the piece of memory behind the address, but only if that holds just what the debug
 * interface reads there. One page at a time, each looked at right before. */
int kput(const kput_t *io, int pid, const void *b, uint64_t va, size_t n) {
  static uint8_t was[4096], there[4096]; uint64_t at = 0; size_t len;
  if(!n || !io->ok(pid) || io->get(pid, va, was, n < 8 ? n : 8)) return -1;
  if(!io->put(pid, va, b, n)) return 0;
  for(size_t i = 0, k; i < n; i += k) {
    int same = 0; k = 4096 - ((va + i) & 4095); if(k > n - i) k = n - i;
    for(int t = 0; t < 4 && !same; t++) {                     /* the game may be writing there as well */
      if(!io->ok(pid) || io->get(pid, va + i, was, k) || io->where(pid, va + i, &at, &len) || len < k || get(io->kget, at, there, k)) return -1;
      same = !memcmp(was, there, k);
    }
    if(!same) return KPUT_OTHER;
    if(io->kput(at, (const uint8_t *)b + i, k)) return -1;
  }
  return 0;
}
