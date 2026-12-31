/* A pretend game. argv: root tid engine[ue|ue16|unity|none] flags
 * flags: x=code protected l=import table filled late m=import in another module
 *        c=closes after 1 s  n=no import  t=TV without 120 Hz
 *        Q=import in three places  Z=import filled a second after the other
 *        K, k=a clock like those of big engines, see big_clock
 *        A=made for the PS5: pictures inside its command lists, it only reads the pad
 *        X=asks which PS4 it runs on, a Pro  I=does not let its resolution be changed
 *        Y=asks how big the TV is  O=has little memory to spare
 *        J=its first function for pictures is never called
 *        g=its pictures are 3840 x 2160 unless it is told that this is a normal PS4  i=always
 *        0=draws 60 by itself  o=asks how much memory there is and leaves none unless that is less than there is
 *        @=describes two settings as Frostbite does on a PC, $=... in a way nobody knows */
#define _GNU_SOURCE
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>
#include <pthread.h>
#include <time.h>
#include <math.h>
typedef struct { double now, before; float step, smooth, weight, per; } hold_t;
static hold_t *clk, *decoy; static void (*setter)(float); static int sets;
/* Two clocks side by side, the way they were met in a real game */
typedef struct { double now, before, real; float step, unscaled, smooth, weight, per, pad; } clk48; static clk48 *sup; static int uneven, pics, nag;
static void *registered(void *p) {
  double t = 5, z = 1 / 59.94; unsigned r = 1; (void)p;
  for(int n = 0;; n++) {
    usleep(16683); r = r * 1103515245 + 12345; t += z + ((int)(r >> 16 & 255) - 128) * 1.5e-6;       /* uneven by up to 0.2 ms */
    if(n == 0 || (nag && n % 90 == 0)) setter(1 / 30.f);        /* the real one asks once, long before the hook is there */
    sup[1].before = sup[1].now; sup[1].now = t; sup[1].real = t + 5; sup[1].step = sup[1].unscaled = (float)(t - sup[1].before); sup[1].per = 1 / sup[1].step;
    int steps = 0;
    while(sup[0].now + (double)sup[0].step <= t) { sup[0].before = sup[0].now; sup[0].now += (double)sup[0].step; sup[0].unscaled = sup[0].step; sup[0].real = sup[0].now + 5; steps++; }
    pics++; uneven += steps != 1;
  }
}
static void *clock_run(void *p) {         /* as Unity: whole fixed steps up to the time of the picture */
  struct timespec a, b; (void)p; clock_gettime(CLOCK_MONOTONIC, &a); double z = 5;
  for(;;) { usleep(16667); clock_gettime(CLOCK_MONOTONIC, &b); double t = z + (double)(b.tv_sec - a.tv_sec) + (double)(b.tv_nsec - a.tv_nsec) / 1e9;
    clk[1].before = clk[1].now; clk[1].now = t; clk[1].step = (float)(t - clk[1].before); clk[1].per = 1 / clk[1].step;
    if(setter) { setter(1 / 30.f); sets++; }
    while(clk[0].now + (double)clk[0].step <= t) { clk[0].before = clk[0].now; clk[0].now += (double)clk[0].step; } }
}
static int rate = -1, mode = 0, tv = 1, neo = 0;
int SetFlipRate(int h, int r) { if(h != 0x1234567) return -1; rate = r; return 0; }
int Open(int a, int b, int c, void *d) { return a == 0xff && !b && !c && !d ? 0x1234567 : -1; }
int Supported(int h, long m, void *a, void *b, long c) { return h == 0x1234567 && m == 15 && !a && !b && !c ? tv : -1; }
int Configure(int h, long m, void *a, void *b, long c) { if(h != 0x1234567 || a || b || c) return -1; mode = (int)m; return 0; }
static pthread_t main_thread; static uint64_t *flip_slot, flip_real; static int badargs, flips;
int Flip9(uint32_t n, void *a, void *b, void *c, void *d, uint32_t h, uint32_t i, uint32_t m, long arg) {
  badargs += n != 1 || a != (void *)11 || b != (void *)12 || c != (void *)13 || d != (void *)14 || h != 0x1234567 || i != 2 || m != 3 || arg != 0x123456789al; flips++; return 77; }
int Pad(int h, void *d) { badargs += h != 5 || d != (void *)99; flips++; return 78; }
/* A game of an engine nobody knows, with a TV that takes a picture every 16.7 ms and
 * its own way to hold itself back: 1 sleeps what is left of 33 ms, 2 the same with
 * nanosleep, 3 waits for the TV twice, 4 looks at the clock without a pause, 5 needs 30 ms to draw */
static double secs(void) { struct timespec a; clock_gettime(CLOCK_MONOTONIC, &a); return (double)a.tv_sec + (double)a.tv_nsec / 1e9; }
static int USleep(uint32_t u) { return usleep(u); }
static int NSleep(const struct timespec *a, struct timespec *b) { return nanosleep(a, b); }
static volatile int film;
static void vblank(void) { double t = secs() * 59.94, w = (floor(t) + 1 - t) / 59.94; usleep((unsigned)(w * 1e6) + 60); }
static int WaitVblank(int h) { badargs += h != 0x1234567; vblank(); return 0; }
/* A PS4 game that hands its command lists over with the picture */
static uint32_t dcb[4096]; static int lists1, lists3, wrong; static uint64_t shots[2] = {0x200000000, 0x201000000};
static int RegBuffers(int h, int start, const uint64_t *a, int n, const uint32_t *at) { badargs += h != 0x1234567 || start || n != 2 || a[1] != shots[1] || at[3] != 1920; return 5; }
static int MapFlex(void **out, size_t len, int prot, int flags) { badargs += prot != 0x33 || flags; *out = mmap(NULL, len, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0); return 0; }
static int Mprot(void *a, size_t n, int prot) { badargs += n != 0x4000 || prot != 1 || ((uint64_t)a & 0x3fff); return mprotect(a, n, PROT_READ | PROT_EXEC); }
static int Submit9(uint32_t n, uint32_t **d, uint32_t *s, uint32_t **c, uint32_t *cs, uint32_t h, uint32_t i, uint32_t m, long arg) {
  badargs += h != 0x1234567 || i > 1 || m != 3 || arg != 0x123456789al || c || cs; flips++;
  if(n == 1) { lists1++; badargs += d[0] != dcb || s[0] != 4000; return 0; }
  lists3++; wrong += n != 3 || d[0] != dcb || s[0] != 4000 - 256 || d[2][0] != 0xc03e1000 || d[2] == dcb + 1000 - 64 || s[2] != 256 || (s[1] & 63);
  uint32_t k = 0, disp = 0; while(k < s[1] / 4) { uint32_t p = d[1][k]; if(p == 0x80000000) { k++; continue; } if(p >> 30 != 3) { wrong++; break; } if((p >> 8 & 255) == 0x15) { disp++; wrong += d[1][k + 1] != 240 || d[1][k + 2] != 135; }
    if((p >> 8 & 255) == 0x47) *(volatile uint32_t *)(d[1][k + 2] | (uint64_t)(d[1][k + 3] & 0xffff) << 32) = d[1][k + 4];       /* done, says the graphics chip */
    if((p >> 8 & 255) == 0x76 && d[1][k + 1] == 0x240) { uint32_t *t = d[1] + k + 2 + (disp ? 8 : 0); wrong += t[0] != (uint32_t)(shots[i] >> 8) || (t[2] & 0x3fff) != 1919 || (t[4] >> 13) != 1919; } k += (p >> 16 & 0x3fff) + 2; }
  wrong += k != s[1] / 4 || disp != 2; return 0; }
/* 6 = the same with 30 pictures a second and room for two more; checks what comes in between */
static int six, fg_pairs, fg_plain, fg_wrong, fg_due = -1, fg_turn, nomem; static uint64_t own[2], fg_last = 0x1000; static uint32_t before = 9;
static uint64_t labels[16]; 
static int crowd, balk, refused; static int SixStat(int h, uint32_t *o) { badargs += h != 0x1234567; memset(o, 0, 64); *(uint64_t *)o = (uint64_t)flips; o[12] = crowd ? 4 : 1; o[13] = crowd ? 4 : 1; return 0; }          /* crowd: many wait for the TV; balk: now and then it takes none of the game's */
static int second, given, tired, late; static int AllocMain(size_t len, size_t align, int type, uint64_t *phys) { badargs += align != 0x10000 || type != 3 || len < 1920 * 1080 * 4; if(nomem == 1 || (nomem == 3 && (len > 16u << 20 || (given && !second)))) return (int)0x8002000c; given++; *phys = 0x7654000; return 0; }
static int MapDirect(void **out, size_t len, int prot, int fl, uint64_t phys, size_t align) { badargs += prot != 0x33 || fl || phys != 0x7654000 || align != 0x10000 || *out; { char *q = mmap(NULL, len + 0x10000, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0); *out = (void *)(((uint64_t)q + 0xffff) & ~0xffffull); } return 0; }
static int freed; static int Release(void *a, size_t n) { freed++; badargs += munmap(a, n) != 0; return 0; } static int Labels(int h, uint64_t **o) { badargs += h != 0x1234567; *o = labels; return 16; }
static int giant; static int RegSix(int h, int start, const uint64_t *a, int n, const uint32_t *at) { badargs += h != 0x1234567 || n != (start && (nomem & 1) && !second ? 1 : 2) || at[3] != (giant ? 3840 : 1920) || (start != 0 && start != 2); if(start == 2 && nomem == 1) return (int)0x80290014; if(start == 2 && nomem == 3 && !second) { own[0] = own[1] = a[0]; badargs += a[0] & 0xffff; return 5; } if(start == 2) { own[0] = a[0]; own[1] = a[1]; badargs += (a[0] | a[1]) & 0xffff || (a[1] > a[0] ? a[1] - a[0] : a[0] - a[1]) < 1920 * 1080 * 4; if(nomem == 2) return (int)0x80290001; } return 5; }
static int SubmitSix(uint32_t n, uint32_t **d, uint32_t *s, uint32_t **c, uint32_t *cs, uint32_t h, uint32_t i, uint32_t m, uint64_t arg) {
  badargs += h != 0x1234567 || c || cs || i > 3;
  if(i > 1 || fg_due >= 0) fg_wrong += m != 1; else badargs += m != 3;
  if(i > 1 && refused) { fg_wrong += 100; refused = 0; }          /* ours is still on the TV: the chip would wait for ever */
  if(i < 2 && balk && !refused && fg_due >= 0 && fg_pairs % 40 == 39) refused = balk;
  if(i < 2 && refused > 1) { if(--refused == balk - 41) { fg_pairs++; fg_due = -1; } return (int)0x80290012; }          /* 41 times for the same one, then it has given up */
  if(i < 2) { flips++; refused = 0;
    if(fg_due >= 0) { fg_pairs++; fg_wrong += n != 1 || d[0][0] != 0xc03e1000 || d[0] == dcb + 1000 - 64 || s[0] != 256 || (int)i != fg_due; } else { fg_plain++; badargs += n != 1 || d[0] != dcb || s[0] != 4000; }
    fg_due = -1; before = i; fg_last = arg; labels[i] = 1; labels[1 - i] = 0; return 0; }
  fg_wrong += n != 3 || d[0] != dcb || s[0] != 4000 - 256 || s[2] != 256 || d[2][0] != 0xc03e1000 || d[2][1] != 0x68750777 || (s[1] & 63) || (int)i - 2 != fg_turn || arg != fg_last || before > 1; if(nomem != 3 || second) fg_turn ^= 1;
  uint32_t k = 0, disp = 0, waits = 0, stamps = 0, *t = 0; while(k < s[1] / 4) { uint32_t p = d[1][k], op = p >> 8 & 255; if(p == 0x80000000) { k++; continue; } if(p >> 30 != 3) { fg_wrong++; break; }
    if(op == 0x15) { disp++; fg_wrong += disp == 2 ? d[1][k + 1] != 8 || d[1][k + 2] != 1 : disp == 6 || disp == 9 ? d[1][k + 1] != 1 || d[1][k + 2] != 1 : disp < 9 ? d[1][k + 1] != 15 || d[1][k + 2] != 9 : disp < 11 ? d[1][k + 1] != 30 || d[1][k + 2] != 17 : d[1][k + 1] != 240 || d[1][k + 2] != 135; }
    if(op == 0x3c && !disp && !d[1][k + 4]) waits += *(uint64_t *)(d[1][k + 2] | (uint64_t)d[1][k + 3] << 32) == 0 && (d[1][k + 2] | (uint64_t)d[1][k + 3] << 32) == (uint64_t)&labels[i];
    if(op == 0x47 && d[1][k + 3] >> 29 == 3) { static uint64_t tick; *(volatile uint64_t *)(d[1][k + 2] | (uint64_t)(d[1][k + 3] & 0xffff) << 32) = tick += late && ++stamps == 2 ? 2200000 : 50000; } else if(op == 0x47) *(volatile uint32_t *)(d[1][k + 2] | (uint64_t)(d[1][k + 3] & 0xffff) << 32) = d[1][k + 4];
    if(op == 0x76 && d[1][k + 1] == 0x240) t = (uint32_t *)(d[1][k + 2] | (uint64_t)d[1][k + 3] << 32); k += (p >> 16 & 0x3fff) + 2; }
  fg_wrong += k != s[1] / 4 || disp != 11 || waits != 1 || !t; if(!t) return 0;
  fg_due = 1 - (int)before; fg_wrong += t[0] != (uint32_t)(shots[before & 1] >> 8) || t[8] != (uint32_t)(shots[fg_due] >> 8) || t[16] != (uint32_t)(own[i - 2] >> 8) || t[28] != 1920 || t[29] != 1080 || t[30] != 120 || t[31] != 68 || t[26] != (120 * 23 + 2) * 68 * 4 + 1616 || t[27] != 0x27fac;
  *(volatile char *)(t[24] | (uint64_t)t[25] << 32) = 1; *(volatile char *)((t[24] | (uint64_t)t[25] << 32) + t[26] - 1) = 1; return 0; }
/* lists handed over in two steps: the work beside the drawing may only begin when the chip says that the last picture is done */
static volatile uint32_t done_word; static uint32_t handed, early, never; static uint64_t *order_got;
static void *chip_side(void *p) { uint32_t v = (uint32_t)(uintptr_t)p; usleep(v % 3 ? 9000 : 100); if(!never) done_word = v; return NULL; }
static int SubmitOne(uint32_t n, uint32_t **d, uint32_t *s, uint32_t **c, uint32_t *cs) {
  pthread_t th; badargs += n != 1 || s[0] != 400 || c != (void *)0x77 || cs != (void *)0x88; pthread_create(&th, NULL, chip_side, (void *)(uintptr_t)d[0][6]); pthread_detach(th); return 0;
}
static void *two_steps(void *p) {
  (void)p; static uint32_t l[100]; uint32_t *d = l, z = 400; uint64_t a = (uint64_t)&done_word; int (*volatile *fn)(uint32_t, uint32_t **, uint32_t *, void *, void *) = (void *)order_got;
  for(uint32_t v = 1;; v++) {
    l[0] = 0xc0001000; l[1] = 5; l[2] = 0xc0044700; l[3] = 0x504; l[4] = (uint32_t)a; l[5] = (uint32_t)(a >> 32) | 1u << 29; l[6] = v;
    badargs += (*fn)(1, &d, &z, (void *)0x77, (void *)0x88) != 0; early += done_word != v; handed++; usleep(12000);
  }
  return NULL;
}
static int swift; static void *handing_over(void *p) { (void)p; dcb[1000 - 64] = 0xc03e1000; for(uint32_t n = 0;; n++) { usleep(six && !swift ? tired && fg_pairs != tired - 1 ? 45000 : 33000 : 16000); if(tired) tired = fg_pairs + 1; uint32_t *d = dcb, s = 4000;
    badargs += ((int (*)(uint32_t, uint32_t **, uint32_t *, void *, void *, uint32_t, uint32_t, uint32_t, long))*(volatile uint64_t *)flip_slot)(1, &d, &s, NULL, NULL, 0x1234567, n & 1, 3, 0x123456789al) != 0 && !refused; } }
static uint64_t *brake_got, *pad_got; static int brake_kind;
static void *own_engine(void *p) {
  double last = secs(); (void)p;
  for(;;) {
    usleep(brake_kind == 5 ? 30000 : 4000);                  /* draws */
    double left = 1 / 30. - (secs() - last);
    if(brake_kind == 1 && left > 0) ((int (*)(uint32_t))*(volatile uint64_t *)&brake_got[0])((uint32_t)(left * 1e6));
    if(brake_kind == 2 && left > 0) { struct timespec a = {0, (long)(left * 1e9)}; ((int (*)(const void *, void *))*(volatile uint64_t *)&brake_got[1])(&a, NULL); badargs += a.tv_nsec != (long)(left * 1e9); }
    if(brake_kind == 3) for(int i = 0; i < 2; i++) ((int (*)(int))*(volatile uint64_t *)&brake_got[2])(0x1234567);
    if(brake_kind == 4) while(secs() - last < 1 / 30.) usleep(200);
    last = secs();
    if(brake_kind != 3) vblank();
    if(film) flips++;                             /* a film: the pictures get to the TV in another way */
    else badargs += ((int (*)(uint32_t, void *, void *, void *, void *, uint32_t, uint32_t, uint32_t, long))*(volatile uint64_t *)flip_slot)(1, (void *)11, (void *)12, (void *)13, (void *)14, 0x1234567, 2, 3, 0x123456789al) != 77;
    if(pad_got) { badargs += ((int (*)(int, void *))*(volatile uint64_t *)pad_got)(5, (void *)99) != 78; flips--; }
  }
}
static void *flipping(void *p) {
  main_thread = pthread_self();
  for(;;) { usleep(16000);
    if(p) badargs += ((int (*)(int, void *))*(volatile uint64_t *)flip_slot)(5, (void *)99) != 78;
    else badargs += ((int (*)(uint32_t, void *, void *, void *, void *, uint32_t, uint32_t, uint32_t, long))*(volatile uint64_t *)flip_slot)(1, (void *)11, (void *)12, (void *)13, (void *)14, 0x1234567, 2, 3, 0x123456789al) != 77; }
}
/* Unreal's table of settings, as TMap<FString, IConsoleObject *> lays it out */
static struct cvar { const char *n; int isf; float v; uint8_t *o; } cv[] = {{"t.MaxFPS",1,30},{"rhi.SyncInterval",0,2},{"r.Tonemapper.Sharpen",1,0},{"r.ScreenPercentage",1,66.7f},{"r.SecondaryScreenPercentage.GameViewport",1,0},
  {"r.DynamicRes.OperationMode",0,1},{"r.MaxAnisotropy",0,4},{"r.MipMapLODBias",1,0},{"r.Streaming.MipBias",1,0},{"r.MotionBlurQuality",0,3},{"r.SceneColorFringeQuality",0,1},{"r.ViewDistanceScale",1,1},{"r.Shadow.MaxResolution",0,1024},
  {"r.Shadow.MaxCSMResolution",0,2048},{"r.Upscale.Quality",0,3},{"r.Streaming.PoolSize",0,1000}};
#define NCV (int)(sizeof(cv) / sizeof(*cv))
static void put_cv(int i, float v) { int32_t x; if(cv[i].isf) memcpy(&x, &v, 4); else x = (int32_t)v; memcpy(cv[i].o + 0x40, &x, 4); memcpy(cv[i].o + 0x44, &x, 4); }
static float get_cv(int i) { int32_t x; memcpy(&x, cv[i].o + 0x44, 4); float f; if(!cv[i].isf) return (float)x; memcpy(&f, &x, 4); return f; }
static void unreal(void) {
  char *h = mmap(NULL, 80u << 20, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0); uint64_t *tab = (uint64_t *)(h + (70u << 20) + 0x1010); char *s = h + (20u << 20); int k = 0;
  for(int i = 0; i < 900; i++) {
    char n[64]; int real = i % 50 == 7 && k < NCV ? k++ : -1; if(real < 0) snprintf(n, sizeof(n), "r.Other.Setting%d", i); else strcpy(n, cv[real].n);
    uint16_t *w = (uint16_t *)s; int len = (int)strlen(n) + 1; for(int q = 0; q < len; q++) w[q] = (uint8_t)n[q]; s += (len * 2 + 31) & ~15;
    uint8_t *o = (uint8_t *)s; s += 0x80; *(uint64_t *)o = 0x100001000; *(uint32_t *)(o + 0x28) = i; *(uint32_t *)(o + 0x30) = 7; *(uint32_t *)(o + 0x34) = 7;
    if(real >= 0) { cv[real].o = o; put_cv(real, cv[real].v); }
    uint64_t *r = tab + i * 4; if(i % 97 == 50) { ((int32_t *)r)[0] = -1; ((int32_t *)r)[1] = 3; continue; }      /* a free row */
    r[0] = (uint64_t)w; ((int32_t *)r)[2] = len; ((int32_t *)r)[3] = (len + 15) & ~7; r[2] = (uint64_t)o; ((int32_t *)r)[6] = i % 5 ? i - 1 : -1; ((int32_t *)r)[7] = i % 512;
  }
  for(int i = 0; i < 400; i++) { uint64_t *r = (uint64_t *)(h + (5u << 20)) + i * 4; r[0] = tab[0]; ((int32_t *)r)[2] = 17; ((int32_t *)r)[3] = 24; r[2] = tab[2]; ((int32_t *)r)[6] = -1; }      /* another table */
}
static int aniso_a, aniso_b, aniso_q, fps_t; static int wrong_thread;
static void Limits(int a, int b) { aniso_a = a; aniso_b = b; wrong_thread += !pthread_equal(pthread_self(), main_thread); }
static void Quality(int a) { aniso_q = a; }
static void Target(int a) { fps_t = a; }
static int scr_w = 1920, scr_h = 1080, stiff; static int Width(void) { return scr_w; }
static int Height(void) { return scr_h; }
static void SetRes(int w, int h, int full, int hz) { wrong_thread += full != 1 || hz || !pthread_equal(pthread_self(), main_thread); if(!stiff) { scr_w = w; scr_h = h; } }
static int which = -1, tv_w = -1, tv_h, pane_w, room = 200; static int Room(uint64_t *o) { *o = (uint64_t)room << 20; return 0; }
static int ResStat(int h, uint32_t *o) { badargs += h != 0x1234567; o[0] = o[2] = 3840; o[1] = o[3] = 2160; o[4] = 60; return 0; } static int IsPro(void) { return 1; }
/* A clock as some big engines have it: K = no step shorter than 1/30 s, k = the step is what the picture took;
 * 8 = that smallest step does not stand in the data, 7 = laid out in another way */
static int deaf, odd;
typedef struct { uint32_t ms, pic, before; float step, stepms, per, rest; } eng_clock; static eng_clock *ec; static float *least; static double ec_s;
static void *big_clock(void *p) { double last = secs(); for(;;) { usleep(16600); double t = secs(), d = t - last; last = t; double lo = deaf ? 1 / 30. : (double)least[0]; if(p && d < lo) d = lo; ec_s += d;
    if(odd) { ec->step = (float)d; ec->stepms = (float)d * 1000; ec->per = 1 / ec->step; ec->rest = 7; continue; }
    ec->before = ec->ms; ec->ms = (uint32_t)(ec_s * 1000); ec->rest = (float)(ec_s * 1000 - ec->ms); ec->pic++; ec->step = (float)d; ec->stepms = (float)d * 1000; ec->per = 1 / ec->step; } }
/* What the video output knows: how many pictures it has shown */
static int FlipStat(int h, uint64_t *o) { badargs += h != 0x1234567; memset(o, 0, 64); o[0] = (uint64_t)flips; return 0; }

static uint64_t DmemSize(void) { return 5056ull << 20; }
static uint8_t *frost, *frost_file; static uint64_t *frost_var; static int frost_twice, frost_other; static uint8_t *frost_clocks;
#define frost_clock (*(int *)(frost_clocks + 0x138))
/* like a real one: the settings of a file are there first, then those that the game goes by, then its clocks are made after them */
/* a level: the game makes two times of its own, with its real code for that */
static void (*frost_make)(void *, int); static uint32_t *frost_t[2]; static int frost_level;
static void frost_load(void) { frost_level++; for(int i = 0; i < 2; i++) { frost_t[i] = (uint32_t *)(frost + (2 << 20) - 0x20000 * (frost_level % 12) + 0x4000 * i); memset(frost_t[i], 0, 64); frost_make(frost_t[i], 30); frost_t[i][4] = 1; frost_t[i][0] = 77; } }
static void *frost_start(void *p) { (void)p; usleep(400000); memcpy(frost, frost_file, 256); if(frost_twice == 1) { memcpy(frost + 4096, frost, 256); if(frost_twice == 1 && frost_other) *(uint64_t *)(frost + 4096) += 8; frost_var[1] = (uint64_t)frost + 4096; } __sync_synchronize(); *frost_var = (uint64_t)frost; usleep(200000); if(frost_twice != 2) *(uint64_t *)(frost_clocks + 0x130) = (uint64_t)frost; frost_clocks[0x128] = 2; *(double *)(frost_clocks + 0x158) = 1 / 30.; *(double *)(frost_clocks + 0x168) = 1; frost_clock = *(int *)(frost + 0x30) > 0 ? *(int *)(frost + 0x30) : 30; frost_load(); return NULL; }
static uint8_t *modes, *modes_code;
static int Dead(void) { badargs++; return 0; }
int IsNeo(void) { neo++; return 0; }
int main(int c, char **v) {
  if(c < 5) return 2;
  const char *f = v[4]; uint64_t base = 0x100000000ull, far = 0x400000000ull;
  size_t text = strchr(f, 'B') ? 0x4000000 : 0x8000;
  uint8_t *t = mmap((void *)base, text, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED, -1, 0);
  char *ro = mmap(t + text, 0x4000, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED, -1, 0);
  uint64_t *got = mmap(t + text + 0x4000, 0x4000, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED, -1, 0);
  uint64_t *mod = mmap((void *)far, 0x4000, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED, -1, 0);
  if(getenv("VF_EDGE")) memset(mmap(t + text + 0x8000, 0x14000, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED, -1, 0), 0x11, 0x14000);       /* its heap, right behind its data */
  memset(t, 0x90, 0x5000);
  if(!strcmp(v[3], "ue")) strcpy(ro + 77, "++UE4+Release-4.27");
  if(!strcmp(v[3], "ue16")) for(int i = 0; "++UE5+"[i]; i++) ro[78 + 2 * i] = "++UE5+"[i];
  if(!strcmp(v[3], "unity")) strcpy(ro + 77, "UnityEngine.CoreModule");
  if(!strcmp(v[3], "ps4")) for(int i = 0; "++UE4+Release-4.18"[i]; i++) t[0x5100 + 2 * i] = "++UE4+Release-4.18"[i], t[0x5101 + 2 * i] = 0;
  if(strchr(f, 'V')) {
    static const char *const nm[] = {"get_fixedUnscaledDeltaTime", "get_fixedDeltaTime", "set_fixedDeltaTime", "get_maximumDeltaTime"};
    char *heap = mmap(NULL, 1 << 20, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0); uint64_t *tab = got + 200; char *str = ro + 0x800; int32_t d; pthread_t th;
    sup = (clk48 *)(heap + 0x4e20); clk48 a = {4.99, 4.956, 5, 1 / 30.f, 1 / 30.f, 1 / 30.f, 0, 30, 0}, b = {5, 4.983, 5, .0167f, .0167f, .0167f, 1, 60, 0}; sup[0] = a; sup[1] = b; got[100] = (uint64_t)heap + 0x4df0;
    uint8_t *q = t + 0x5910;                         /* three small functions of the usual kind, side by side */
    static const uint8_t code[] = {0x48,0x8b,0x05,0,0,0,0,0xc5,0xfa,0x10,0x40,0x4c,0xc3,0x90,0x90,0x90, 0x48,0x8b,0x05,0,0,0,0,0xc5,0xfa,0x10,0x40,0x48,0xc3,0x90,0x90,0x90,
      0xc5,0xfa,0x10,0x0d,0,0,0,0,0x48,0x8b,0x05,0,0,0,0,0xc5,0xf2,0x5f,0xc0,0xc5,0xfa,0x11,0x40,0x48,0xc3}; memcpy(q, code, sizeof(code));
    d = (int32_t)((uint8_t *)(got + 100) - (q + 7)); memcpy(q + 3, &d, 4); d -= 16; memcpy(q + 19, &d, 4);
    *(float *)(ro + 0x700) = .0001f; d = (int32_t)((uint8_t *)ro + 0x700 - (q + 40)); memcpy(q + 36, &d, 4); d = (int32_t)((uint8_t *)(got + 100) - (q + 47)); memcpy(q + 43, &d, 4);
    for(int i = 0; i < 4; i++) { strcpy(str + 80 * i, "UnityEngine.Time::"); strcat(str + 80 * i, nm[i]); tab[i] = (uint64_t)(str + 80 * i); tab[5 + i] = (uint64_t)q + (uint64_t)i * 16; }
    if(strchr(f, 'C') || strchr(f, 'D')) {           /* no lists: each is handed over by code, name first (C) or function first (D) */
      int fst = !!strchr(f, 'D'); uint8_t *w = t + 0x7000;
      for(int i = 0; i < 4; i++, w += 19) {
        uint64_t two[2] = {(uint64_t)(str + 80 * i), i == 3 ? (uint64_t)q : (uint64_t)q + (uint64_t)i * 16};
        for(int j = 0; j < 2; j++) { uint8_t *z = w + 7 * j; int is_fn = j ^ fst; z[0] = 0x48; z[1] = 0x8d; z[2] = is_fn ? 0x35 : 0x3d; d = (int32_t)(two[is_fn] - (uint64_t)(z + 7)); memcpy(z + 3, &d, 4); }
        w[14] = 0xe8; memset(w + 15, 0, 4); tab[i] = tab[5 + i] = 0;
      }
      static const char *const more[] = {"UnityEngine.Texture::SetGlobalAnisotropicFilteringLimits", "UnityEngine.QualitySettings::set_anisotropicFiltering", "UnityEngine.Application::set_targetFrameRate", "UnityEngine.Screen::get_width", "UnityEngine.Screen::get_height", "UnityEngine.Screen::SetResolution"};
      void *to[] = {Limits, Quality, Target, Width, Height, SetRes}; stiff = !!strchr(f, 'I');
      for(int i = 0; i < 6; i++, w += 19) {             /* a jump in the game's code to each */
        uint8_t *j = t + 0x7400 + 32 * i; j[0] = 0x48; j[1] = 0xb8; memcpy(j + 2, &to[i], 8); j[10] = 0xff; j[11] = 0xe0; strcpy(ro + 0x1000 + 80 * i, more[i]);
        uint64_t two[2] = {(uint64_t)(ro + 0x1000 + 80 * i), (uint64_t)j};
        for(int q = 0; q < 2; q++) { uint8_t *z = w + 7 * q; int is_fn = q ^ fst; z[0] = 0x48; z[1] = 0x8d; z[2] = is_fn ? 0x35 : 0x3d; d = (int32_t)(two[is_fn] - (uint64_t)(z + 7)); memcpy(z + 3, &d, 4); }
        w[14] = 0xe8; memset(w + 15, 0, 4);
      }
    } else
    tab[4] = (uint64_t)t + 0x100, tab[8] = (uint64_t)q;     /* something else between the two lists */
    nag = !!strchr(f, 'N'); setter = (void (*)(float))(q + 32); pthread_create(&th, NULL, registered, NULL);
  }
  if(strchr(f, 'W')) unreal();
  if(strchr(f, '&')) {         /* the usual forms of a limit: into an object, a variable, a step into an object far in, whole numbers; and two that are none */
    static const uint8_t code[] = {0x41, 0xc7, 0x46, 0x28, 0, 0, 0xf0, 0x41, 0xc7, 0x05, 0, 0, 0, 0, 0, 0, 0xf0, 0x41, 0xc7, 0x83, 0x44, 1, 0, 0, 0x89, 0x88, 0x08, 0x3d, 0x48, 0xb8, 30, 0, 0, 0, 1, 0, 0, 0, 0xc7, 0xc0, 0, 0, 0xf0, 0x41, 0x90, 0x90, 0, 0, 0xf0, 0x41};
    int32_t d = (int32_t)((uint8_t *)&got[1300] - (t + 0x5200 + 18)); memcpy(t + 0x5200, code, sizeof(code)); memcpy(t + 0x5200 + 10, &d, 4); *(float *)&got[1300] = 30;
  }
  if(strchr(f, ';')) {         /* an engine with five modes, one of them for 60 */
    static const uint8_t sw[] = {0x41, 0x8b, 0x54, 0x24, 8, 0x48, 0x83, 0xfa, 4, 0x0f, 0x87, 0x9a, 0, 0, 0, 0x48, 0x8d, 0x0d, 0, 0, 0, 0, 0x48, 0x63, 0x14, 0x91, 0x48, 1, 0xca, 0xff, 0xe2},
      m60[] = {0x41, 0xc7, 0x44, 0x24, 12, 1, 0, 0, 0, 0x41, 0xc6, 0x44, 0x24, 16, 1, 0x41, 0xc7, 0x44, 0x24, 20, 0x89, 0x88, 0x88, 0x3c, 0xeb, 0x3c, 0x41, 0xc7, 0x44, 0x24, 12, 1, 0, 0, 0}, last[] = {0x49, 0x89, 0x8c, 0x24, 0x60, 2, 0, 0},
      task[] = {0x48, 0x8d, 5, 1, 2, 3, 4, 0x48, 0x83, 0xc0, 16, 0x48, 0x89, 0x45, 0xc0, 0xc7, 0x45, 0xc8, 0x89, 0x88, 8, 0x3d, 0x48, 0x8d, 5, 1, 2, 3, 4, 0x48, 0x83, 0x38, 0, 0x75, 0x21, 0x48},
      world[] = {0xc7, 0x45, 0xb8, 0x89, 0x88, 8, 0x3d, 0x49, 0x8b, 0x86, 0xc8, 0, 0, 0, 0x48, 0x89, 0x45, 0xc0, 0x48, 0x8b, 7, 0xff, 0x50, 0x48}, cnt[] = {0xc5, 0xfa, 0x2a, 0xc2, 0xc5, 0xfa, 0x59, 5, 0, 0, 0, 0, 0xc5, 0xfa, 0x5e, 0x43, 8};
    uint8_t *c = t + 0x5400; memcpy(c, sw, sizeof(sw)); memcpy(c + 0x44, m60, sizeof(m60)); memcpy(c + 0xa0, last, sizeof(last)); int32_t d = 0x200 - 22, off[] = {0x22, 0x33, 0x44, 0x5e, 0x80};
    memcpy(c + 18, &d, 4); for(int i = 0; i < 5; i++) { d = off[i] - 0x200; memcpy(c + 0x200 + 4 * i, &d, 4); }
    memcpy(c + 0x300, task, sizeof(task)); if(!strchr(f, '=')) memcpy(c + 0x340, world, sizeof(world)); memcpy(c + 0x380, cnt, sizeof(cnt)); d = 0x400 - 0x38c; memcpy(c + 0x388, &d, 4); *(float *)(c + 0x400) = 1 / 30.f; if(strchr(f, '~')) { d = 0x400 - 0x424; memcpy(c + 0x420, &d, 4); c[0x41f] = 5; }
    if(!strchr(f, '|')) { static const uint8_t end[] = {0x41, 0x83, 0xfc, 2, 0x7f, 0x1d, 0x48, 0x8d, 0x3d, 0, 0, 0, 0, 0x48, 0x8d, 0x35, 1, 2, 3, 4, 0xc5, 0xfa, 0x11, 0x4d, 0xd4, 0xe8, 1, 2, 3, 4, 0xc5, 0xfa, 0x10, 0x4d, 0xd4};
      memcpy(c + 0x440, end, sizeof(end)); d = 0x480 - 0x44d; memcpy(c + 0x449, &d, 4); strcpy((char *)c + 0x480, "a.cpp(3199) : Assertion Failed (nBaseSamples >= 3)"); }
    modes = calloc(1, 4096); *(uint64_t *)modes = (uint64_t)got + 64; modes[8] = 4; modes[12] = 1; *(float *)(modes + 20) = 1 / 30.f; *(int *)(modes + 0x264) = 30; got[1295] = (uint64_t)modes; modes_code = c;
  }
  if(strpbrk(f, "@$")) {
    static const char *const nm[] = {"MaxSimFps", "ForceSimRate", "MaxVariableFps", "GameTimeSettings"}; uint64_t *row = got + 1200; frost = mmap((void *)0x500000000, 8 << 20, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED, -1, 0);          /* as the first PS4 games: at the same place every time */ frost += (3 << 20) - 16;
    for(int i = 0; i < 4; i++) { strcpy(ro + 0x2001 + 40 * i, nm[i]); row[i * 3] = (uint64_t)ro + 0x2001 + 40 * i; row[i * 3 + 1] = strchr(f, '$') ? 0x1234567800000000 : 0x2d | (uint64_t)(0x24 + 12 * i) << 16; row[i * 3 + 2] = (uint64_t)got; }
    frost_file = frost; *(uint64_t *)frost = (uint64_t)got + 64; *(float *)(frost + 0x24) = *(float *)(frost + 0x3c) = 30; *(int *)(frost + 0x30) = strchr(f, '~') ? 0 : 30;
    row[1 * 3 + 2] = (uint64_t)got + 256; strcpy(ro + 0x2001 + 160, "VariableSimTickTimeEnable"); row[12] = (uint64_t)ro + 0x2001 + 160; row[13] = (uint64_t)0x46 << 16; row[14] = (uint64_t)got + 512;        /* a whole number, as in a real one */
    if(strchr(f, '$')) row[13] = 0x1234567800000000;
    static const uint8_t mk[] = {0xc7, 0x07, 0, 0, 0, 0, 0x89, 0xf0, 0xc4, 0xe1, 0xfa, 0x2a, 0xc0, 0xc5, 0xfa, 0x10, 0x0d, 0x23, 0, 0, 0, 0x89, 0x47, 0x04, 0xc5, 0xf2, 0x5e, 0xc0, 0xc5, 0xfa, 0x11, 0x47, 0x14, 0xc3};
    memcpy(t + 0x5a00, mk, sizeof(mk)); *(float *)(t + 0x5a38) = 1; if(strchr(f, '#')) t[0x5a07] = 0xf8; frost_make = (void (*)(void *, int))(t + 0x5a00);
    frost = frost_file + (2 << 20); frost_var = got + 1290; frost_other = !!strchr(f, '?'); frost_twice = strchr(f, '=') ? 1 : strchr(f, '|') ? 2 : 0; frost_clocks = frost + 65536; pthread_t th; pthread_create(&th, NULL, frost_start, NULL);
  }
  if(strchr(f, 'K') || strchr(f, 'k')) { pthread_t th; ec = (eng_clock *)(got + 1000); ec_s = 100; ec->pic = 500; least = (float *)(got + 1100); deaf = !!strchr(f, '8'); odd = !!strchr(f, '7'); if(strchr(f, 'K')) least[0] = least[1] = 1 / 30.f;
    pthread_create(&th, NULL, big_clock, strchr(f, 'K') ? (void *)1 : NULL); }
  static uint64_t mgr_ptr;                            /* found through got[100] */
  if(strchr(f, 'T') || strchr(f, 'L') || strchr(f, 'R')) {
    const char *nm[] = {"UnityEngine.Time::get_time", "UnityEngine.Time::get_fixedDeltaTime", "UnityEngine.Time::set_fixedDeltaTime"};
    uint64_t *tab = got + 200; char *str = ro + 0x800; uint64_t fn[3];
    for(int i = 0; i < 3; i++) { strcpy(str + i * 64, nm[i]); fn[i] = (uint64_t)t + 0x1000 + (uint64_t)i * 0x100; }
    uint8_t *q = t + 0x1100;                          /* the getter: push rbp; mov rbp,rsp; call manager; vmovss xmm0,[rax+0x48]; pop rbp; ret */
    static const uint8_t g1[] = {0x55, 0x48, 0x89, 0xe5, 0xe8, 0, 0, 0, 0, 0xc5, 0xfa, 0x10, 0x40, 0x48, 0x5d, 0xc3}; memcpy(q, g1, sizeof(g1));
    int32_t d = (int32_t)(0x2000 - 0x1109); memcpy(q + 5, &d, 4);
    q = t + 0x2000;
    if(strchr(f, 'R')) {                              /* mov edi,7; jmp get; get: movsxd rax,edi; lea rcx,[list]; mov rax,[rcx+rax*8]; ret */
      static const uint8_t m[] = {0xbf, 7, 0, 0, 0, 0xe9, 0x06, 0, 0, 0, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x48, 0x63, 0xc7, 0x48, 0x8d, 0x0d, 0, 0, 0, 0, 0x48, 0x8b, 0x04, 0xc1, 0xc3}; memcpy(q, m, sizeof(m));
      d = (int32_t)((uint8_t *)(got + 93) - (q + 26)); memcpy(q + 22, &d, 4);
    } else { static const uint8_t m[] = {0x48, 0x8b, 0x05, 0, 0, 0, 0, 0xc3}; memcpy(q, m, 8); d = (int32_t)((uint8_t *)(got + 100) - (q + 7)); memcpy(q + 3, &d, 4); }
    q = t + 0x1200;                                    /* the setter: mov rax,[manager]; vmovss [rax+0x48],xmm0; ret */
    { static const uint8_t st[] = {0x48, 0x8b, 0x05, 0, 0, 0, 0, 0xc5, 0xfa, 0x11, 0x40, 0x48, 0xc3}; memcpy(q, st, sizeof(st)); d = (int32_t)((uint8_t *)(got + 100) - (q + 7)); memcpy(q + 3, &d, 4); }
    if(strchr(f, 'S')) setter = (void (*)(float))(t + 0x1200);
    if(strchr(f, 'L')) for(int i = 1; i < 3; i++) {    /* one after the other, by code */
      q = t + 0x3000 + (i - 1) * 19; static const uint8_t c1[] = {0x48, 0x8d, 0x3d, 0, 0, 0, 0, 0x48, 0x8d, 0x35, 0, 0, 0, 0, 0xe8, 0, 0, 0, 0}; memcpy(q, c1, sizeof(c1));
      d = (int32_t)((uint8_t *)str + 64 * i - (q + 7)); memcpy(q + 3, &d, 4); d = (int32_t)(fn[i] - (uint64_t)(q + 14)); memcpy(q + 10, &d, 4);
    }
    else for(int i = 0; i < 3; i++) { tab[i] = (uint64_t)(str + i * 64); tab[4 + i] = fn[i]; }
  }
  (void)mgr_ptr;
  mprotect(t, text, strchr(f, 'E') ? PROT_EXEC : PROT_READ | PROT_EXEC); mprotect(ro, 0x4000, PROT_READ);
  if(strchr(f, 't')) tv = 0;
  if(strchr(f, 'U')) {
    size_t big = 200u << 20; char *heap = mmap(NULL, big, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0); pthread_t th;
    clk = (hold_t *)(heap + (150u << 20) + 0x18); decoy = (hold_t *)(heap + (20u << 20) - 24);        /* across two reads */
    hold_t a = {5, 5 - 1 / 30., 1 / 30.f, 1 / 30.f, 0, 30}, d = {5, 4.98, .0167f, .0167f, 0, 1 / .0167f}; clk[0] = decoy[0] = a; clk[1] = decoy[1] = d;
    mprotect(heap + (150u << 20) - 4096, 4096, PROT_NONE); strcpy(heap + 5000, "x2019.2.17f1");   /* the clock at the very start of a block */
    got[100] = (uint64_t)clk - 0x38;
    pthread_create(&th, NULL, clock_run, NULL);
  }
  char p[256], q[256]; snprintf(p, sizeof(p), "%s/run/%d", v[1], getpid()); snprintf(q, sizeof(q), "%s/tmp%d", v[1], getpid());
  FILE *o = fopen(q, "w");
  fprintf(o, "tid %s\nmod eboot.bin %llx\nsym sceVideoOutSetFlipRate %llx\nsym sceVideoOutOpen %llx\nsym sceVideoOutIsOutputSupported %llx\nsym sceVideoOutConfigureOutput %llx\nsym sceKernelIsNeoMode %llx\n",
    v[2], (unsigned long long)base, (unsigned long long)&SetFlipRate, (unsigned long long)&Open, (unsigned long long)&Supported, (unsigned long long)&Configure, (unsigned long long)&IsNeo);
  if(strchr(f, 'F') || strchr(f, 'G')) {
    int pad = !!strchr(f, 'G'); pthread_t th; flip_slot = &got[11]; *flip_slot = flip_real = pad ? (uint64_t)&Pad : (uint64_t)&Flip9;
    fprintf(o, "sym %s %llx\n", pad ? "scePadReadState" : strchr(f, 'A') ? "sceAgcSuspendPoint" : strchr(f, 'J') ? "sceGnmSubmitDone" : "sceGnmSubmitAndFlipCommandBuffers", (unsigned long long)flip_real);
    if(strpbrk(f, "A>")) { pad_got = &got[14]; *pad_got = (uint64_t)&Pad; fprintf(o, "sym scePadReadState %llx\nsym sceVideoOutGetFlipStatus %llx\n", (unsigned long long)&Pad, (unsigned long long)&FlipStat); }
    if(strchr(f, 'J')) { got[13] = (uint64_t)&Dead; fprintf(o, "sym sceGnmSubmitAndFlipCommandBuffers %llx\n", (unsigned long long)got[13]); }      /* there, never called */
    if(strchr(f, 'P')) { *flip_slot = flip_real = strchr(f, '6') ? (uint64_t)&SubmitSix : (uint64_t)&Submit9; got[12] = strchr(f, '6') ? (uint64_t)&RegSix : (uint64_t)&RegBuffers; fprintf(o, "sym sceGnmSubmitAndFlipCommandBuffers %llx\nsym sceVideoOutRegisterBuffers %llx\nsym sceKernelMapFlexibleMemory %llx\nsym sceKernelMprotect %llx\nsym sceKernelAvailableFlexibleMemorySize %llx\n", (unsigned long long)flip_real, (unsigned long long)got[12], (unsigned long long)&MapFlex, (unsigned long long)&Mprot, (unsigned long long)&Room); if(strchr(f, 'O')) room = 60;
      if(strchr(f, '6')) { six = 1; swift = !!strchr(f, '0'); second = !!strchr(f, 'j'); tired = !!strchr(f, 'm'); late = !!strchr(f, 'z'); crowd = !!strchr(f, 'q'); balk = strchr(f, 'x') ? 44 : strchr(f, 'y') ? 4 : 0; fprintf(o, "sym sceVideoOutGetFlipStatus %llx\n", (unsigned long long)&SixStat);       /* z = the last one is always long on the TV */
                 /* m = gets slower for every picture in between */ nomem = strchr(f, '9') ? 2 : strchr(f, 'O') ? 1 : strchr(f, 'h') ? 3 : 0; fprintf(o, "sym sceKernelAllocateMainDirectMemory %llx\nsym sceKernelMapDirectMemory %llx\nsym sceVideoOutGetBufferLabelAddress %llx\nsym sceKernelReleaseFlexibleMemory %llx\n", (unsigned long long)&AllocMain, (unsigned long long)&MapDirect, (unsigned long long)&Labels, (unsigned long long)&Release); room = 27; }
      pthread_create(&th, NULL, handing_over, NULL); }
    else if(strpbrk(f, "12345")) { brake_kind = *strpbrk(f, "12345") - '0'; brake_got = &got[20]; brake_got[0] = (uint64_t)&USleep; brake_got[1] = (uint64_t)&NSleep; brake_got[2] = (uint64_t)&WaitVblank;
      fprintf(o, "sym sceKernelUsleep %llx\nsym nanosleep %llx\nsym sceVideoOutWaitVblank %llx\n", (unsigned long long)brake_got[0], (unsigned long long)brake_got[1], (unsigned long long)brake_got[2]); pthread_create(&th, NULL, own_engine, NULL); }
    else if(!strchr(f, 'H')) pthread_create(&th, NULL, flipping, pad ? (void *)1 : NULL);
  }
  if(strpbrk(f, "!%")) { pthread_t th; never = !!strchr(f, '%'); order_got = &got[21]; *order_got = (uint64_t)&SubmitOne; fprintf(o, "sym sceGnmSubmitCommandBuffers %llx\nsym sceKernelUsleep %llx\n", (unsigned long long)&SubmitOne, (unsigned long long)&USleep); pthread_create(&th, NULL, two_steps, NULL); }
  if(strchr(f, 'o')) { got[18] = (uint64_t)&DmemSize; nomem = 1; fprintf(o, "sym sceKernelGetDirectMemorySize %llx\n", (unsigned long long)&DmemSize); }
  if(strchr(f, 'Y')) { got[17] = (uint64_t)&ResStat; fprintf(o, "sym sceVideoOutGetResolutionStatus %llx\n", (unsigned long long)&ResStat); }
  if(strchr(f, 'X')) { got[16] = (uint64_t)&IsPro; fprintf(o, "sym sceKernelIsNeoMode %llx\n", (unsigned long long)&IsPro); }
  fclose(o); rename(q, p);
  uint64_t *slot = strchr(f, 'm') ? &mod[9] : &got[5];
  if(strchr(f, 'l')) usleep(700000);
  if(strchr(f, 'Z')) { got[7] = (uint64_t)&Open; usleep(1000000); }
  if(!strchr(f, 'n')) *slot = (uint64_t)&SetFlipRate;
  if(strchr(f, 'Q')) mod[9] = got[6] = (uint64_t)&SetFlipRate;
  got[7] = (uint64_t)&Open;
  if(strchr(f, 'h')) usleep(150000); else if(strchr(f, 'l')) usleep(600000); else usleep(1500000);          /* h = in a hurry */
  int h = ((int (*)(int, int, int, void *))got[7])(0xff, 0, 0, NULL), r = 0;
  if(got[17]) { uint32_t o[12] = {0}; badargs += ((int (*)(int, uint32_t *))got[17])(0x1234567, o) != 0 || o[4] != 60; tv_w = (int)o[0]; tv_h = (int)o[1]; pane_w = (int)o[2]; }
  if(got[18]) { uint64_t z = ((uint64_t (*)(void))got[18])(); badargs += z > DmemSize(); if(z < DmemSize()) nomem = 0; }
  if(got[16]) which = ((int (*)(void))got[16])();
  if(strchr(f, 'g') && (which || strchr(f, 'i'))) giant = 1;
  if(strstr(f, "FP")) { uint32_t at[12] = {0x80000000, 0, 0, giant ? 3840 : 1920, giant ? 2160 : 1080, giant ? 3840 : 1920}; badargs += ((int (*)(int, int, const uint64_t *, int, const uint32_t *))got[12])(h, 0, shots, 2, at) != 5; }
  if(*slot) r = ((int (*)(int, int))*slot)(h, 1);
  unsigned sum = 0; if(!strchr(f, 'E')) for(size_t i = 0; i < text; i++) sum = sum * 31 + t[i];
  printf("{\"handle\":%d,\"ret\":%d,\"rate\":%d,\"mode\":%d,\"neo\":%d,\"text\":%u}\n", h, r, rate, mode, neo, sum); fflush(stdout);
  if(strchr(f, 'c')) { unlink(p); return 0; }
  int ch = getchar();                               /* "a" = ask again, "d ADDR LEN" = show bytes */
  while(ch != EOF) {
    if(ch == 'a') { rate = -1; ((int (*)(int, int))*slot)(h, 1); printf("{\"rate\":%d}\n", rate); fflush(stdout); }
    if(ch == 'w') { for(int i = 0; i < 11; i++) printf("%g ", (double)get_cv(i)); puts(""); fflush(stdout); }
    if(ch == 'W') { put_cv(3, 50); puts(""); fflush(stdout); }
    if(ch == 'y') { printf("%d %d %d %d %d\n", aniso_a, aniso_b, aniso_q, fps_t, wrong_thread); fflush(stdout); }
    if(ch == 'q') { uint32_t at[12] = {0x80000000, 0, 0, 1280, 720, 1280}; ((int (*)(int, int, const uint64_t *, int, const uint32_t *))got[12])(h, 0, shots, 2, at); badargs = 0; puts(""); fflush(stdout); }
    if(ch == 'p') { printf("%d %d %d %d\n", lists1, lists3, wrong, badargs); lists1 = lists3 = 0; fflush(stdout); }
    if(ch == '!') { printf("%u %u %d %d\n", handed, early, badargs, *order_got == (uint64_t)&SubmitOne); handed = early = 0; fflush(stdout); }
    if(ch == '*' && modes) { printf("%d %g %g %g\n", modes[8], 1 / (double)*(float *)(modes_code + 0x312), 1 / (double)*(float *)(modes_code + 0x343), 1 / (double)*(float *)(modes_code + 0x400)); fflush(stdout); }
    if(ch == '+' && modes) { printf("%d %d\n", modes_code[0x446], modes_code[0x448]); fflush(stdout); }
    if(ch == 'j') { printf("%g %d %g %d %d %d %d %.0f\n", (double)*(float *)(frost + 0x24), *(int *)(frost + 0x30), (double)*(float *)(frost + 0x3c), frost[0x46], frost_clock, frost_t[0] ? (int)frost_t[0][1] : 0, frost_t[1] ? (int)frost_t[1][1] : 0, frost_t[1] ? 1 / (double)*(float *)&frost_t[1][5] : 0.); fflush(stdout); }
    if(ch == 'i') { printf("%g %d\n", (double)*(float *)(frost_file + 0x24), *(int *)(frost_file + 0x30)); fflush(stdout); }
    if(ch == 'J') { memcpy(frost, frost_file, 256); frost_load(); *(uint32_t *)(frost_clocks + 0x13c) = 1; puts(""); fflush(stdout); }        /* a level is loaded */
    if(ch == '2') { film = !film; puts(""); fflush(stdout); }
    if(ch == '7') { printf("%d\n", freed); fflush(stdout); }
    if(ch == '6' || ch == 'Y') { printf("%d %d %d %d\n", fg_plain, fg_pairs, fg_wrong, badargs); fg_plain = fg_pairs = 0; fflush(stdout); }
    if(ch == 'b') { printf("%d %d\n", brake_got[0] == (uint64_t)&USleep && brake_got[1] == (uint64_t)&NSleep && brake_got[2] == (uint64_t)&WaitVblank, badargs); fflush(stdout); }
    if(ch == 'r') { printf("%d %d %d\n", rate, badargs, *flip_slot == flip_real || *flip_slot == (uint64_t)t + text - 32); fflush(stdout); }
    if(ch == 'z') { printf("%d %d %d %d %d %d %d\n", scr_w, scr_h, wrong_thread, which, tv_w, tv_h, pane_w); fflush(stdout); }
    if(ch == 'k') { puts(least[0] == least[1] && (least[0] == 1 / 30.f || !least[0]) ? "untouched" : "changed"); fflush(stdout); }
    if(ch == 't') { printf("%f\n", 1 / (double)clk[0].step); fflush(stdout); }
    if(ch == 'x') { puts(decoy[0].step == 1 / 30.f ? "decoys fine" : "decoy changed"); fflush(stdout); }
    if(ch == 'v') { int a = uneven, b = pics; sleep(8); printf("%f %d %d\n", 1 / (double)sup[0].step, uneven - a, pics - b); fflush(stdout); }
    if(ch == 's') { setter(1 / 240.f); printf("%f\n", 1 / (double)clk[0].step); fflush(stdout); }
    if(ch == 'd') { unsigned long a, n; if(scanf("%lx %lu", &a, &n) == 2) { for(unsigned long i = 0; i < n; i++) printf("%02x", t[a + i]); puts(""); fflush(stdout); } }
    ch = getchar();
  }
  unlink(p); return 0;
}
