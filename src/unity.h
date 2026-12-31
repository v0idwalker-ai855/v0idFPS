/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include "plat.h"
#define UNITY_STEP (1.001f / 60.0f)        /* as the TV: 59.94 a second */
enum { UN_NONE, UN_LOOK, UN_ON, UN_FAIL };
typedef struct { uint64_t at; uint8_t old[5]; } unity_hook_t;
/* The step stands nowhere it could be written: the engine is asked to read it (WAY_READ), to set it (WAY_SET) and to read it again (WAY_CHECK), each
 * in the game's own thread, see watch.c. WAY_ON = it holds */
enum { WAY_NONE, WAY_READ, WAY_SET, WAY_CHECK, WAY_ON, WAY_NO };
typedef struct { int state, phase, ncand, tries; uint64_t started, next, pos, at, read, ok; float was; double then; uint64_t since, began; int told, ver, asked, fast, direct, again, laid, nudges, checks; double c0, m0, p0; uint64_t c0_at, m_at; float hz, want, pic; uint64_t maint, nudged; int bursts, burst, b_have, h[4], b_n0; uint64_t b_until; double b_ref, b_now, b_pic; float lo, hi, slo, shi, plo, phi; int way, again_n; uint64_t get, set, way_at; unity_hook_t hook; int full; } unity_t;        /* full: the output runs at 120 Hz and the game draws more than 60 */
void unity_reset(unity_t *u);
int  unity_step(unity_t *u, int pid, uint64_t now);
uint64_t unity_getter(void);
uint64_t unity_setter(int pid, uint64_t base);
uint64_t unity_ask(int pid, uint64_t base, int *is_double);
int  unity_hold(int pid, uint64_t base, unity_hook_t *h);
void unity_release(int pid, unity_hook_t *h);
int  unity_right(int pid, uint64_t *at);
uint64_t unity_function(int pid, uint64_t base, const char *name);
void unity_said(unity_t *u, int pid, uint64_t base, uint64_t now, float step);       /* the answer to WAY_READ and WAY_CHECK; WAY_SET has none */
void unity_off(unity_t *u, int pid);
