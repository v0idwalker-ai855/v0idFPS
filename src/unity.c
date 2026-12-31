/* SPDX-License-Identifier: GPL-3.0-or-later
 * Unity draws every picture but moves bodies on a clock of their own, often 50
 * or 30 times a second. At 60 pictures a second that shows as judder. This
 * finds the clock in the running game (only data, no code) and sets it to 60.
 *
 * Unity keeps, for each of its clocks, one after the other:
 *   double now, before; float step, smooth, weight, per_second;
 * The first is the fixed one: it is told from all else by going on in whole steps. */
#include <math.h>
#include <string.h>
#include "unity.h"

#define CHUNK (256 * 1024)
#define SLICE (2u << 20)           /* read per turn, and then a rest as long as that took: a running game loses pictures otherwise, see icall.c */
#define MAX_CAND 8192
typedef struct { double now, before; float step, smooth, weight, per; } hold_t;
_Static_assert(sizeof(hold_t) == 32, "layout");

static vma_t v[4096];
static uint8_t buf[CHUNK + 128];
static struct { uint64_t at; int wide; hold_t h; } cand[MAX_CAND];

static size_t read_what_can_be(int pid, uint64_t a, size_t len) {
  if(!plat_read(pid, a, buf, len)) return len;
  size_t got = 0;
  for(size_t o = 0; o < len; o += 0x4000) {
    size_t k = len - o > 0x4000 ? 0x4000 : len - o;
    if(plat_read(pid, a + o, buf + o, k)) memset(buf + o, 0, k); else got += k;
  }
  return got;
}

/* The version, for the log: "2018.4.12f1". */
static void version(unity_t *u, const uint8_t *b, size_t n) {
  for(const uint8_t *p = b, *e = b + n - 16; n > 16 && !u->ver && p < e && (p = memchr(p, '.', (size_t)(e - p))); p++) {
    if(p - b < 4 || p[-4] != '2' || p[-3] != '0' || p[-2] < '1' || p[-2] > '2' || p[2] != '.') continue;
    size_t k = 3; while(k < 6 && p[k] >= '0' && p[k] <= '9') k++;
    if(k == 3 || (p[k] != 'f' && p[k] != 'p') || p[k + 1] < '0' || p[k + 1] > '9') continue;
    u->ver = 1; plat_log("Unity %.*s", (int)(k + 6), (const char *)p - 4);
  }
}

static int usual(float s) {
  static const float f[] = {0.02f, 1 / 30.f, 0.0333f, 0.03333f, 0.033333f, 0.033f, 0.025f, 0.04f, 0.03f};
  for(size_t i = 0; i < sizeof(f) / sizeof(*f); i++) if(s == f[i]) return 1;
  return 0;
}

/* A clock that goes in whole steps: "now" is "before" and one step. */
static int is_fixed(const hold_t *h) {
  if(!(h->step > 0.0168f && h->step < 0.0501f) || !(h->now > 0.5 && h->now < 1e6) || !(h->before > 0) || h->before > h->now) return 0;
  double d = h->now - h->before;
  return fabs(d - (double)h->step) < 2e-4 || d == 0 || (usual(h->step) && d < 1);
}
static int has_per(const hold_t *h) { float one = h->step * h->per; return one > 0.999f && one < 1.001f; }

/* The other layout, found in a Unity game for PS4, one after the other
 * for the fixed clock and for the pictures:
 *   double now, before, real; float step, unscaled, smooth, weight, per; pad */
typedef struct { double now, before, real; float step, unscaled, smooth, weight, per, pad; } clock_t2;
_Static_assert(sizeof(clock_t2) == 48, "layout");

static int alike(const clock_t2 c[2]) {
  return c[0].step > 0.0001f && c[0].step < 1 && c[0].now > 0 && c[0].now < 1e6 && c[1].now > 0 && c[1].now < 1e6 && fabs(c[0].now - c[1].now) < 1 && c[0].before <= c[0].now && c[1].step > 0.0005f && c[1].step < 1;
}
static int wide(int pid, uint64_t at, clock_t2 c[2]) { return !plat_read(pid, at - 24, c, 96) && alike(c); }

/* Both clocks, in whichever layout; *off is how far "now" is before the step. */
static int clocks(int pid, uint64_t at, clock_t2 c[2], int *off) {
  hold_t h[2];
  *off = 24; if(wide(pid, at, c)) return 1;
  *off = 16; if(plat_read(pid, at - 16, h, 64)) return 0;
  memset(c, 0, 96);
  for(int i = 0; i < 2; i++) { c[i].now = h[i].now; c[i].before = h[i].before; c[i].step = h[i].step; }
  return alike(c) && fabs(h[0].now - h[0].before - (double)h[0].step) < 2e-4;
}

static int is_wide(const clock_t2 c[2]) {
  return c[0].step > 0.0168f && c[0].step < 0.0501f && c[0].now > 0.5 && alike(c) && fabs(c[0].now - c[0].before - (double)c[0].step) < 2e-4 &&
    fabs((c[0].real - c[0].now) - (c[1].real - c[1].now)) < 1e-5;
}

static void candidates(unity_t *u, const uint8_t *b, size_t n, uint64_t va) {
  for(size_t i = 0; i + 32 <= n; i += 8) {
    float s;
    if(i + 96 <= n && (memcpy(&s, b + i + 24, 4), s > 0.0168f && s < 0.0501f)) {
      clock_t2 c[2]; memcpy(c, b + i, 96);
      if(is_wide(c) && u->ncand < MAX_CAND && !(u->ncand && cand[u->ncand - 1].at >= va + i)) {
        cand[u->ncand].at = va + i; cand[u->ncand].wide = 1; cand[u->ncand].h.now = c[0].now; cand[u->ncand++].h.step = s; continue;
      }
    }
    memcpy(&s, b + i + 16, 4);
    if(!(s > 0.0168f && s < 0.0501f)) continue;
    hold_t a; memcpy(&a, b + i, 32);
    if(is_fixed(&a) && u->ncand < MAX_CAND && !(u->ncand && cand[u->ncand - 1].at >= va + i)) {      /* reads overlap */ cand[u->ncand].at = va + i; cand[u->ncand].wide = 0; cand[u->ncand++].h = a; }
  }
}

/* For the log, when the layout is another one: places that hold what every
 * Unity game has together, the fixed step, the longest step and the one of
 * particles (0.02 or so, 0.3333, 0.03). */
static int hints;
static void hint(const uint8_t *b, size_t n, uint64_t va) {
  for(size_t i = 0; i + 1024 <= n && hints < 8; i += 4) {
    float m; memcpy(&m, b + i, 4);
    if(m != 0.33333334f && m != 0.3333f) continue;
    size_t from = i > 320 ? i - 320 : 0; int fixed = 0, part = 0;
    for(size_t k = from; k < i + 128; k += 4) { float f; memcpy(&f, b + k, 4); fixed |= f == 0.02f || f == 0.033333335f || f == 0.0333f || f == 0.033f || f == 0.04f || f == 0.025f; part |= f == 0.03f; }
    if(!fixed || !part) continue;
    hints++;
    plat_log("hint %d at 0x%llx, 0x%zx before", hints, (unsigned long long)(va + i), i - from);
    for(size_t k = from; k < i + 128; k += 64) {
      char l[200]; size_t at = 0; static const char hex[] = "0123456789abcdef";
      for(size_t q = 0; q < 64; q++) { if(q && !(q & 3)) l[at++] = ' '; l[at++] = hex[b[k + q] >> 4]; l[at++] = hex[b[k + q] & 15]; }
      l[at] = 0; plat_log("  %s", l);
    }
    i += 256;
  }
}

static int put(int pid, uint64_t at, float step) {
  float per = 1.0f / step; hold_t h;
  if(plat_read(pid, at, &h, 32)) return -1;
  int both = has_per(&h);
  return plat_write_data(pid, at + 16, &step, 4) || (both && plat_write_data(pid, at + 28, &per, 4));
}

/* The step stands on 8 bytes. Right behind it is a copy that the engine writes
 * again at every step: changing that one does nothing. */
int unity_right(int pid, uint64_t *at) {
  clock_t2 c[2];
  if((*at & 7) != 4 || !wide(pid, *at - 4, c) || !(c[0].step > 0.004f && c[0].step < 0.0501f)) return 0;
  *at -= 4;
  plat_log("that was the copy, the step itself is at 0x%llx: %f", (unsigned long long)*at, (double)c[0].step);
  return 1;
}

/* The step, and what Unity keeps with it: the smoothed one and 1/step. The copy
 * right behind it is the engine's business. */
static int lay(int pid, uint64_t at, float was, float step) {
  float x, per = 1.0f / step;
  if(plat_write_data(pid, at, &step, 4)) return -1;
  if(!plat_read(pid, at + 8, &x, 4) && x == was) plat_write_data(pid, at + 8, &step, 4);
  for(uint64_t k = 12; k <= 16; k += 4) if(!plat_read(pid, at + k, &x, 4) && x * was > 0.999f && x * was < 1.001f) plat_write_data(pid, at + k, &per, 4);
  return 0;
}

/* How often bodies really move, over two seconds of the game's own time. */
static void measure(unity_t *u, int pid, uint64_t now) {
  clock_t2 c[2]; int off;
  if(!clocks(pid, u->at, c, &off) || c[0].step < 0.001f) return;
  u->pic = u->pic > 0 ? u->pic * 0.95f + c[1].step * 0.05f : c[1].step;
  double p = c[1].now - u->p0;
  if(u->m_at && p >= 0 && p < 2) return;
  if(u->m_at && p < 4 && now > u->m_at) {
    double real = (double)(now - u->m_at) / 1000, n = (c[0].now - u->m0) / (double)c[0].step;
    if(p > real * 0.9 && p < real * 1.1) {       /* not in slow motion, nor over a pause */
      float was = u->hz; u->hz = (float)(n / real);
      if(was < 1 || fabsf(u->hz - was) > 5) plat_log("measured: bodies move %.1f times a second, pictures %.1f", (double)u->hz, 1.0 / (double)u->pic);
      /* where the output runs at 120 Hz each picture is there for one 120th of a second or for some of them: with steps of that length there are always whole
       * ones in it, also at 90 a second. More pictures than the output shows are only a loading screen */
      float want = !u->full || u->pic > 0.0145f ? UNITY_STEP : u->pic > 0.006f && u->pic < 0.0128f ? UNITY_STEP / 2 : u->want;
      if(want != u->want && c[0].step == u->want && !lay(pid, u->at, c[0].step, want)) { u->want = want; plat_log("movement clock: %.1f a second, as the pictures", 1.0 / (double)want); }
    }
  }
  u->m_at = now; u->m0 = c[0].now; u->p0 = c[1].now;
}

/* With as many steps as pictures there should be one step in each. When the
 * two clocks change places at every other picture there are none and two in
 * turn, and all trembles. So the pictures are kept in the middle of a step. */
static void centre(unity_t *u, int pid, uint64_t now) {
  clock_t2 c[2], again[2]; int off;
  if(now - u->nudged < 1000 || !clocks(pid, u->at, c, &off)) return;
  double step = (double)c[0].step, ph = (c[1].now - c[0].now) / step;
  if((double)c[1].step > step * 0.87 && (double)c[1].step < step * 1.13 && ph >= 0 && ph < 1 && (ph < 0.2 || ph > 0.8)) {
    if(++u->checks < 2) return;                 /* not from one look, it may be half-way through a picture */
    double to = c[1].now - step / 2; int o2;
    if(clocks(pid, u->at, again, &o2) && o2 == off && again[0].now == c[0].now && again[1].now == c[1].now && !plat_write_data(pid, u->at - (uint64_t)off, &to, 8)) {
      if(u->nudges++ < 12) plat_log("pictures put in the middle of a step, they were at %.2f", ph);
      u->nudged = now;
    }
  }
  u->checks = 0;
}

/* Five seconds, looked at every two milliseconds: how many steps each picture
 * got. This tells apart what one can only see as "it trembles". */
static void watch_closely(unity_t *u, int pid, uint64_t now) {
  clock_t2 c[2]; int off;
  if(!u->burst) {
    u->burst = 1; u->b_until = now + 5000; u->b_have = 0; memset(u->h, 0, sizeof(u->h)); u->b_n0 = u->nudges;
    u->lo = u->slo = u->plo = 9; u->hi = u->shi = u->phi = 0;
  }
  if(now >= u->b_until) {
    u->burst = 0; u->bursts++;
    int all = u->h[0] + u->h[1] + u->h[2] + u->h[3];
    if(all) plat_log("5 s, %d pictures with 0/1/2/more steps: %d/%d/%d/%d. Picture %.1f to %.1f ms, step %.2f to %.2f ms, place %.2f to %.2f, moved %d times, set back %d", all, u->h[0], u->h[1], u->h[2], u->h[3],
      (double)u->lo * 1000, (double)u->hi * 1000, (double)u->slo * 1000, (double)u->shi * 1000, (double)u->plo, (double)u->phi, u->nudges - u->b_n0, u->again);
    else { plat_log("5 s without a picture to count"); if(u->bursts < 6) u->bursts--; u->since = now - (u->bursts ? 20000 : 0); }
    return;
  }
  if(!clocks(pid, u->at, c, &off)) return;
  if(!u->b_have) { u->b_have = 1; u->b_ref = c[0].now; }
  else if(c[1].now != u->b_pic) {               /* a new picture: what was there last is how the one before ended */
    int n = (int)floor((u->b_now - u->b_ref) / (double)c[0].step + 0.5);
    if(u->b_have++ > 1 && c[1].now > u->b_pic) u->h[n < 0 ? 0 : n > 3 ? 3 : n]++;
    u->b_ref = u->b_now;
    if(c[1].before != u->b_pic) u->b_have = 1;   /* a picture went by unseen */
    float ph = (float)((u->b_pic - u->b_now) / (double)c[0].step);
    if(u->b_have > 3) { if(ph < u->plo) u->plo = ph; if(ph > u->phi) u->phi = ph; }
    if(c[1].step < u->lo) u->lo = c[1].step;
    if(c[1].step > u->hi) u->hi = c[1].step;
  }
  if(c[0].step < u->slo) u->slo = c[0].step;
  if(c[0].step > u->shi) u->shi = c[0].step;
  u->b_now = c[0].now; u->b_pic = c[1].now;
}

/* What lies around the step, for the log. */
static void look(int pid, uint64_t at, const char *when) {
  uint8_t c[96]; char l[260]; size_t k = 0; static const char hex[] = "0123456789abcdef";
  if(plat_read(pid, at - 32, c, sizeof(c))) return;
  for(size_t i = 0; i < sizeof(c); i++) { if(i && !(i & 3)) l[k++] = ' '; l[k++] = hex[c[i] >> 4]; l[k++] = hex[c[i] & 15]; }
  l[k] = 0; plat_log("  clock %s: %s", when, l);
}

void unity_reset(unity_t *u) { memset(u, 0, sizeof(*u)); }

void unity_said(unity_t *u, int pid, uint64_t base, uint64_t now, float step) {
  int fine = step > 0.004f && step < 0.0501f;
  u->way_at = now;
  if(u->way == WAY_READ) {
    if(!fine) { plat_log("the engine says %f for its step: not used", (double)step); u->way = WAY_NO; return; }
    if(u->was == 0) plat_log("the engine itself says: %.1f steps a second", 1.0 / (double)step);
    if(step > 0.0168f) { u->was = step; u->way = WAY_SET; return; }
  } else if(u->way == WAY_SET) { u->way = WAY_CHECK; return; }
  else if(u->way == WAY_CHECK) {
    if(!fine || step > 0.0168f) { plat_log("the engine did not take the new step, it says %f", (double)step); u->way = WAY_NO; return; }
    if(!u->hook.at) { plat_log("movement clock: from %.1f to %.1f a second, set by the engine itself", 1.0 / (double)u->was, 1.0 / (double)step); if(!u->laid) unity_hold(pid, base, &u->hook); u->laid = 1; }
  } else return;
  u->way = WAY_ON; u->state = UN_ON; if(!u->since) u->since = now;
}

void unity_off(unity_t *u, int pid) {
  unity_release(pid, &u->hook);
  if(u->way) { unity_reset(u); return; }
  if(u->direct) { if(u->state == UN_ON) { lay(pid, u->at, u->want, u->was); plat_log("movement clock put back to %.1f", 1.0 / (double)u->was); } unity_reset(u); return; }
  if(u->state == UN_ON) { put(pid, u->at, u->was); plat_log("movement clock put back to %.1f", 1.0 / (double)u->was); }
  unity_reset(u);
}

int unity_step(unity_t *u, int pid, uint64_t now) {
  if(now < u->next) return u->state;
  if(u->state == UN_ON && u->direct) {
    static const uint32_t when[] = {8000, 25000, 60000};
    if(u->burst || (u->bursts < 3 && now - u->since > when[u->bursts])) watch_closely(u, pid, now);
    int calm = u->hook.at && now - u->since > 70000 ? 50 : 20;       /* nothing left to measure closely */
    u->next = now + (uint64_t)(u->burst ? 1 : u->hook.at ? calm : 5);        /* without the hook, faster than the game */
    if(now < u->maint) return u->state;
    u->maint = now + (uint64_t)(u->hook.at ? calm : 5);
    float f = 0;
    if(unity_right(pid, &u->at)) { u->again = 0; if(!plat_read(pid, u->at, &f, 4)) u->was = f; }
    if(plat_read(pid, u->at, &f, 4) || !(f > 0.0001f && f < 0.51f)) { plat_log("the step reads %f, looking again", (double)f); unity_release(pid, &u->hook); unity_reset(u); u->next = now + 1000; return u->state; }
    if(f > u->want * 1.005f) { u->again++; lay(pid, u->at, f, u->want); }
    else centre(u, pid, now);
    measure(u, pid, now);
    if(u->told < 1 && now - u->since > 6000) { u->told = 1; look(pid, u->at, "after 6 s"); }
    return u->state;
  }
  if(u->way && u->way != WAY_NO) {              /* what it does next is up to the game's thread */
    u->next = now + 100;
    if(u->way != WAY_ON) { if(now > u->way_at + 15000) { plat_log("the engine was asked for its step and did not answer"); u->way = u->state == UN_ON ? WAY_ON : WAY_NO; u->way_at = now; } }
    else if(!u->hook.at && now > u->way_at + 30000) { u->way = WAY_READ; u->way_at = now; }          /* a new scene may set it again */
    return u->state;
  }
  if(u->state == UN_ON) {                       /* a new scene may set it again */
    hold_t h;
    u->next = now + 500;
    if(plat_read(pid, u->at, &h, 32) || !(h.step > 0.002f && h.step < 0.51f) || h.now + 1 < h.before) { plat_log("the movement clock is gone, looking again"); unity_reset(u); u->next = now + 1000; return u->state; }
    if(!u->told && now - u->since > 3000) {
      u->told = 1;
      plat_log("movement clock: %.1f steps a second now", (h.now - u->then) / (double)h.step * 1000 / (double)(now - u->since));
      u->hz = (float)((h.now - u->then) / (double)h.step * 1000 / (double)(now - u->since));
    }
    if(h.step > 0.0168f && !put(pid, u->at, UNITY_STEP)) u->was = h.step;
    return u->state;
  }
  if(!u->started) { hints = 0; u->started = now; u->next = now + 3000; u->state = UN_LOOK; return u->state; }   /* let it load */
  if(u->asked < 3 && !u->phase && !u->pos) {     /* the engine may still be starting: up to three times */
    uint64_t base = plat_module(pid, "eboot.bin"); int dbl = 0; hold_t h; double d = 0;
    u->asked++;
    uint64_t at = base ? unity_ask(pid, base, &dbl) : 0;
    if(at && dbl) { plat_read(pid, at, &d, 8); plat_log("the step is a double at 0x%llx: %f", (unsigned long long)at, d); }
    else if(at) {
      float f = 0, set = UNITY_STEP; (void)h;
      unity_right(pid, &at); plat_read(pid, at, &f, 4); look(pid, at, "found");
      plat_log("the step is at 0x%llx: %f", (unsigned long long)at, (double)f);
      if(f > 0.004f && f < 0.0501f) {            /* one that is fast enough is held as well, the game may slow it down later */
        u->at = at; u->was = f; u->since = now; u->direct = 1; u->want = UNITY_STEP;
        unity_hold(pid, base, &u->hook);
        if(f <= 0.0168f || !lay(pid, at, f, set)) {
          u->state = UN_ON; u->next = now + 5;
          if(f > 0.0168f) plat_log("movement clock: from %.1f to %.1f a second", 1.0 / (double)f, 1.0 / (double)set); else plat_log("the engine moves at %.1f a second already", 1.0 / (double)f);
          return u->state;
        }
        unity_release(pid, &u->hook); u->direct = 0;
        plat_log("it could not be written");
      }
    }
    u->next = now + (at ? 1000 : 4000);
    if(at) u->asked = 3;
    else if(dbl < 0) u->asked++;                 /* once more is enough */
    /* while the engine is starting its step cannot be followed yet, a few seconds later it can: only then is the engine itself asked */
    if((!at || dbl) && (dbl > 0 || u->asked >= 3) && unity_getter() && u->way == WAY_NONE) {
      u->get = unity_getter(); u->set = unity_setter(pid, base); u->way = u->set ? WAY_READ : WAY_NO; u->way_at = now; u->asked = 3;
      if(u->set) { plat_log("the engine is asked to set its step itself"); return u->state; }
    }
    if(!at && !dbl && u->asked < 3 && unity_getter()) return u->state;          /* once more first, the memory is only searched after that */
  }
  if(u->phase == 0) {
    if(!u->pos) { u->began = now; if(!u->tries) plat_log("looking for the movement clock"); }
    static int n, turns; uint64_t left = SLICE, from = plat_ms();
    if(!u->pos || !(++turns & 31)) n = plat_vmas(pid, v, 4096);
    int i = 0;
    while(i < n && v[i].end <= u->pos) i++;
    for(; i < n && left; i++) {
      if((v[i].prot & (P_R | P_W | P_X)) != (P_R | P_W)) continue;
      uint64_t a = v[i].start > u->pos ? v[i].start : u->pos;
      for(; a < v[i].end && left; a += CHUNK) {
        size_t len = v[i].end - a > CHUNK + 88 ? CHUNK + 88 : v[i].end - a;
        left -= left < CHUNK ? left : CHUNK; u->read += len;
        size_t got = read_what_can_be(pid, a, len);
        u->ok += got;
        if(got) {
          candidates(u, buf, len, a);
          if(!u->ver) version(u, buf, len);
          if(!u->tries) hint(buf, len, a);
        }
      }
      u->pos = a < v[i].end ? a : v[i].end;
    }
    if(i < n || !left) { uint64_t took = plat_ms() - from; u->next = now + took + (took < 5 ? 5 : took > 100 ? 100 : took); return u->state; }
    u->phase = 1; u->next = now + 700; u->pos = 0;
    return u->state;
  }
  /* the real one went on, by whole steps */
  int found = 0, full = 0;
  for(int i = 0; i < u->ncand; i++) {
    hold_t h, *o = &cand[i].h;
    if(cand[i].wide) {
      clock_t2 c[2];
      if(plat_read(pid, cand[i].at, c, 96) || !is_wide(c) || c[0].step != o->step || c[0].now <= o->now) continue;
      double k = (c[0].now - o->now) / (double)c[0].step;
      if(k < 1 || k > 400 || fabs(k - floor(k + 0.5)) > 0.02 || lay(pid, cand[i].at + 24, c[0].step, UNITY_STEP)) continue;
      u->at = cand[i].at + 24; u->was = c[0].step; u->direct = 1; u->want = UNITY_STEP; u->state = UN_ON; u->since = now; u->next = now + 5;
      plat_log("movement clock found by its looks at 0x%llx: from %.1f to %.1f a second", (unsigned long long)u->at, 1.0 / (double)u->was, 1.0 / (double)UNITY_STEP);
      return u->state;
    }
    if(plat_read(pid, cand[i].at, &h, 32) || !is_fixed(&h) || h.step != o->step || h.now <= o->now) continue;
    double k = (h.now - o->now) / (double)h.step;
    if(k < 1 || k > 400 || fabs(k - floor(k + 0.5)) > 0.02) continue;
    if(found < 6) plat_log("  at 0x%llx: %.1f a second, went on %.2f s%s", (unsigned long long)cand[i].at, 1.0 / (double)h.step, h.now - o->now, has_per(&h) ? ", complete" : "");
    if(found++ && (full || !has_per(&h))) continue;     /* the complete one first */
    full = has_per(&h); u->at = cand[i].at; u->was = h.step; u->then = h.now;
  }
  plat_log("movement clock: %d candidates in %llu of %llu MB and %.1f s, %d go on", u->ncand, (unsigned long long)u->ok >> 20, (unsigned long long)u->read >> 20, (double)(now - u->began) / 1000, found);
  if(found && !put(pid, u->at, UNITY_STEP)) {
    u->state = UN_ON; u->next = now + 500; u->since = now;
    plat_log("movement clock at 0x%llx: from %.1f to %.1f a second", (unsigned long long)u->at, 1.0 / (double)u->was, 1.0 / (double)UNITY_STEP);
    return u->state;
  }
  /* paused or loading: those there are looked at some more before all of the memory is gone through again */
  if(u->ncand && !found && ++u->again_n < 5) { u->next = now + 1000; return u->state; }
  u->again_n = 0;
  u->ncand = 0; u->phase = 0; u->read = u->ok = 0; u->next = now + 4000;       /* paused or loading: again */
  if(++u->tries >= 3) u->next = now + (u->tries < 6 ? 15000 : u->tries < 10 ? 60000 : 300000);        /* less and less often: it is not likely to turn up any more */
  if(u->tries == 8) { u->state = UN_FAIL; plat_log("movement clock not found so far, still trying"); }
  return u->state;
}
