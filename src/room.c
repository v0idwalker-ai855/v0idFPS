/* SPDX-License-Identifier: GPL-3.0-or-later
 * Many games take all the memory there is for pictures at their start, and none
 * is left for ours. Only for a game in which pictures in between were wanted and
 * refused for that reason, and only from its next start on, it takes a little
 * less. Two ways, nothing else:
 *
 * ROOM_FIXED: the size of its one big block stands in its code. In one big PS5 game it is
 * there ten times, as a whole 8 byte number, and with all ten made smaller the
 * game runs as before: ps5-vicefx by windystrife (docs/base-ps5-11.40), ViceTuner
 * by HSgod and LPZ-Framegen by LPZ (all GPL-3.0) do that at places known for one
 * version. Here the number is recognised instead: it is the only one of its kind
 * (4 GB and more, whole 2 MB, no round number of GB, no fraction, at least four times, always
 * loaded into a register). All places are changed or none, so the game never has
 * two opinions of how big its block is.
 *
 * ROOM_ASKS: it asks the system how much there is. That differs from console to
 * console, so such a game goes by the answer. It is told less.
 *
 * It is never told a wrong size for a block that it has got. */
#include <stdio.h>
#include <string.h>
#include "plat.h"
#include "room.h"
#define MB(x) ((unsigned long long)(x) >> 20)
#define BIG (2ull << 20)
#define LEAST (1ull << 32)                /* smaller ones could stand there in too many other ways */
#define MOST (14ull << 30)
#define PIECE (1u << 20)
#define SEEN 256
static vma_t v[4096]; static uint8_t b[PIECE + 16];
static struct { uint64_t x; int n; } seen[SEEN];

static int loads(const uint8_t *p) { return (p[0] == 0x48 || p[0] == 0x49) && (p[1] & 0xf8) == 0xb8; }      /* mov r64, imm64 */
static int whole(uint64_t x) { return x > LEAST && x < MOST && !(x & (BIG - 1)) && (x & ((1ull << 30) - 1)); }
/* Two numbers of 4 bytes side by side look like one big size when the first is a usual fraction: 1.0 and 2 is 9208 MB.
 * Seen in a real game, 87 times. As a fraction, half a size of memory is next to nothing or huge */
static int fraction(uint64_t x) { uint32_t e = (uint32_t)x >> 23 & 0xff; return e > 127 - 24 && e < 127 + 24; }
static uint64_t u64_at(const uint8_t *p) { uint64_t x; memcpy(&x, p, 8); return x; }
static uint32_t u32_at(const uint8_t *p) { uint32_t x; memcpy(&x, p, 4); return x; }

/* The parts of the game itself. b has 10 bytes of what was before in front of each piece. */
typedef int piece_t(const uint8_t *p, size_t n, uint64_t at, int prot, void *a);
static int each(int pid, uint64_t base, piece_t *f, void *a) {
  int n = plat_vmas(pid, v, 4096); uint64_t end = base;
  for(int i = 0; i < n; i++) {
    if(v[i].end <= base) continue;
    if(v[i].start > end + 0x1000000 || v[i].start >= base + (1ull << 30)) break;
    end = v[i].end;
    if(!(v[i].prot & (P_R | P_X))) continue;
    if((v[i].prot & P_X) && !plat_code_open(pid, v[i].start)) return -1;       /* cannot be read: nothing is known then */
    for(uint64_t s = v[i].start; s < v[i].end; s += PIECE) {
      uint64_t from = s == v[i].start ? s : s - 10; size_t len = v[i].end - from > PIECE + 10 ? PIECE + 10 : v[i].end - from;
      if(plat_read(pid, from, b, len)) { if(v[i].prot & P_X) return -1; continue; }
      int r = f(b, len, from, v[i].prot, a); if(r) return r;
    }
  }
  return 0;
}

/* A number that is met at the end of a piece comes again in the next: each is counted where it ends. */
static int first_time(size_t k, size_t len, uint64_t at, uint64_t *last) { (void)len; if(at + k <= *last && *last) return 0; *last = at + k; return 1; }
typedef struct { uint64_t last; int full; } collect_t;
static int collect(const uint8_t *p, size_t n, uint64_t at, int prot, void *a) {
  collect_t *c = a;
  if(!(prot & P_X)) return 0;
  for(size_t k = 0; k + 10 <= n; k++) {
    if(!loads(p + k)) continue;
    uint64_t x = u64_at(p + k + 2); if(!whole(x) || fraction(x) || !first_time(k + 2, n, at, &c->last)) continue;
    int i = 0; while(i < SEEN && seen[i].n && seen[i].x != x) i++;
    if(i == SEEN) { c->full = 1; return 1; }
    seen[i].x = x; seen[i].n++;
  }
  return 0;
}
/* sure: it is there so often that it can be nothing else. Then the same digits somewhere else are taken for chance, and only said:
 * in one game its number of pages is there as well, and those who only make the ten smaller have it running */
typedef struct { uint64_t base, x, last; room_t *r; const char *odd; int sure, notes; } places_t;
static int doubt(places_t *q, const char *why) { if(q->sure) { q->notes++; return 0; } q->odd = why; return 1; }
#define SURE 8
static int places(const uint8_t *p, size_t n, uint64_t at, int prot, void *a) {
  places_t *q = a; room_t *r = q->r;
  if(!(prot & P_X)) {                    /* what it has in memory of its own may be its count of what is used; a constant may not be there */
    if(!(prot & P_W)) for(size_t k = 0; k + 8 <= n; k++) if(u64_at(p + k) == q->x && doubt(q, "it stands among its constants as well")) return 1;
    return 0;
  }
  for(size_t k = 0; k + 8 <= n; k++) {
    uint64_t x = u64_at(p + k);
    if(x == q->x - 1 && doubt(q, "one less than it stands in its code as well")) return 1;
    if(x == q->x) {
      if(!first_time(k, n, at, &q->last)) continue;
      if(k < 2 || !loads(p + k - 2)) { if(doubt(q, "it stands in its code in another way as well")) return 1; continue; }
      if(r->n == ROOM_AT) { q->odd = "it stands in its code too often"; return 1; }
      r->at[r->n++] = (uint32_t)(at + k - q->base);
    }
    if(k && ((p[k - 1] & 0xf8) == 0xb8 || p[k - 1] == 0x3d || (k > 1 && p[k - 2] == 0x81 && p[k - 1] >= 0xc0)))
      for(int s = 12; s <= 16; s += 2) if(u32_at(p + k) == (uint32_t)(q->x >> s) && doubt(q, "its number of pages stands in its code as well")) return 1;
  }
  return 0;
}
static int slots(const uint8_t *p, size_t n, uint64_t at, int prot, void *a) {
  places_t *q = a; room_t *r = q->r;
  if(prot & P_X) return 0;
  for(size_t k = (8 - (at & 7)) & 7; k + 8 <= n; k += 8) if(u64_at(p + k) == q->x && (!r->n || at + k - q->base > r->at[r->n - 1])) { if(r->n == ROOM_AT) { q->odd = "asked for in too many places"; return 1; } r->at[r->n++] = (uint32_t)(at + k - q->base); }
  return 0;
}

int room_learn(int pid, uint64_t base, const char *tid, uint64_t fn_size, uint64_t two, uint64_t one, room_t *r) {
  collect_t c = {0}; int hit = -1, many = 0; char m[256] = ""; size_t w = 0;
  r->n = r->kind = 0; r->size = r->cut = 0; two = (two + BIG - 1) & ~(BIG - 1); one = (one + BIG - 1) & ~(BIG - 1); if(!one || !base) return 0;
  memset(seen, 0, sizeof(seen));
  if(each(pid, base, collect, &c)) { plat_log("%s: no room can be made in its memory: %s", tid, c.full ? "too many big numbers in its code" : "its code cannot be read"); return 0; }
  for(int i = 0; i < SEEN && seen[i].n; i++) {
    if(seen[i].n >= 4) { many++; hit = i; }
    if(w < sizeof(m) - 40) w += (size_t)snprintf(m + w, sizeof(m) - w, " %llu MB x%d", MB(seen[i].x), seen[i].n);
  }
  plat_log("%s: big sizes in its code:%s", tid, w ? m : " none");
  if(many > 1) { plat_log("%s: no room can be made in its memory: more than one size may be that of its block", tid); return 0; }
  if(many) {
    places_t q = {base, seen[hit].x, 0, r, NULL, seen[hit].n >= SURE, 0}; r->size = q.x; r->kind = ROOM_FIXED;
    r->cut = two <= r->size / 32 ? two : one;
    int bad = each(pid, base, places, &q);
    if(q.notes) plat_log("%s: the same digits are in %d other places, left alone", tid, q.notes);
    if(!bad && r->n != seen[hit].n) q.odd = "it was not found the same way twice";
    if(!bad && r->cut > r->size / 32) q.odd = "it would be too much less";
    if(bad < 0) q.odd = "its code cannot be read";
    if(q.odd) { plat_log("%s: no room can be made in its memory: %llu MB, %s", tid, MB(r->size), q.odd); r->kind = r->n = 0; return 0; }
    plat_log("%s: takes a block of %llu MB, a fixed size, %d times in its code. From its next start on %llu MB less, for pictures in between", tid, MB(r->size), r->n, MB(r->cut)); return 1;
  }
  places_t q = {base, fn_size, 0, r, NULL, 0, 0}; r->cut = two; r->kind = ROOM_ASKS;
  if(!fn_size || each(pid, base, slots, &q) || !r->n) { plat_log("%s: no room can be made in its memory: %s", tid, q.odd ? q.odd : "it has no fixed size that is known and does not ask how much there is"); r->kind = r->n = 0; return 0; }
  plat_log("%s: asks how much memory there is. From its next start on it is told %llu MB less, for pictures in between", tid, MB(r->cut)); return 1;
}

int room_smaller(int pid, uint64_t base, const char *tid, const room_t *r) {          /* -1 = not loaded yet */
  uint8_t p[10]; uint64_t less = r->size - r->cut; int k = 0;
  if(r->kind != ROOM_FIXED || r->n < 4 || r->n > ROOM_AT || !whole(r->size) || !r->cut || r->cut & (BIG - 1) || r->cut > r->size / 32) return 0;
  for(int i = 0; i < r->n; i++) if(plat_read(pid, base + r->at[i] - 2, p, 10) || !(p[0] | p[1] | p[2] | p[3] | p[4] | p[5] | p[6] | p[7])) return -1;
  for(int i = 0; i < r->n; i++) if(plat_read(pid, base + r->at[i] - 2, p, 10) || !loads(p) || u64_at(p + 2) != r->size) { plat_log("%s: its code is not the one that was looked through, left as it is", tid); return 0; }
  for(; k < r->n; k++) if(plat_write_code(pid, base + r->at[k], &less, 8) || plat_read(pid, base + r->at[k], p, 8) || u64_at(p) != less) break;
  if(k < r->n) {
    int bad = 0; for(; k >= 0; k--) bad |= plat_write_code(pid, base + r->at[k], &r->size, 8) || plat_read(pid, base + r->at[k], p, 8) || u64_at(p) != r->size;
    plat_log("%s: its code could not be written, %s", tid, bad ? "AND NOT PUT BACK: close the game" : "all as it was"); return 0;
  }
  plat_log("%s: its block is %llu MB instead of %llu, in %d places", tid, MB(less), MB(r->size), r->n); return 1;
}

int room_tell(int pid, uint64_t base, const char *tid, const room_t *r, uint64_t fn, uint64_t stub) {
  uint8_t c[ROOM_STUB], old[ROOM_STUB], *p = c; uint64_t x; uint32_t cut = (uint32_t)r->cut;
  if(r->kind != ROOM_ASKS || r->n < 1 || r->n > ROOM_AT || !fn || !stub || !r->cut || r->cut >= 1u << 30 || plat_read(pid, stub, old, sizeof(old))) return 0;
  for(size_t i = 0; i < sizeof(old); i++) if(old[i] != old[0] || (old[0] && old[0] != 0xcc)) { plat_log("%s: no room at the end of its code to tell it of less memory", tid); return 0; }
  for(int i = 0; i < r->n; i++) if(plat_read(pid, base + r->at[i], &x, 8) || x != fn) { plat_log("%s: does not ask for its memory where it did, left as it is", tid); return 0; }
  /* sub rsp,8; call the system's; cmp rax,1 GB; jb out; sub rax,cut; out: add rsp,8; ret */
  static const uint8_t in[] = {0x48, 0x83, 0xec, 0x08, 0x48, 0xb8}, mid[] = {0xff, 0xd0, 0x48, 0x3d, 0, 0, 0, 0x40, 0x72, 0x06, 0x48, 0x2d}, out[] = {0x48, 0x83, 0xc4, 0x08, 0xc3};
  memset(c, 0xcc, sizeof(c)); memcpy(p, in, sizeof(in)); p += sizeof(in); memcpy(p, &fn, 8); p += 8; memcpy(p, mid, sizeof(mid)); p += sizeof(mid); memcpy(p, &cut, 4); p += 4; memcpy(p, out, sizeof(out));
  if(plat_write_code(pid, stub, c, sizeof(c)) || plat_read(pid, stub, old, sizeof(old)) || memcmp(c, old, sizeof(c))) { plat_log("%s: could not be told of less memory", tid); return 0; }
  for(int i = 0; i < r->n; i++) if(plat_write_data(pid, base + r->at[i], &stub, 8)) { for(; i >= 0; i--) plat_write_data(pid, base + r->at[i], &fn, 8); plat_log("%s: could not be told of less memory", tid); return 0; }
  plat_log("%s: is told that there are %llu MB less memory", tid, MB(r->cut)); return 1;
}
