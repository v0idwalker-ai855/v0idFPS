/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include "plat.h"
#define UNITY_STEP (1.001f / 60.0f)        /* as the TV: 59.94 a second */
enum { UN_NONE, UN_LOOK, UN_ON, UN_FAIL };
typedef struct { uint64_t at; uint8_t old[5]; } unity_hook_t;
typedef struct { int state, phase, ncand, tries; uint64_t started, next, pos, at, read, ok; float was; double then; uint64_t since, began; int told, ver, asked, fast, direct, again, laid, nudges, checks; double c0, m0, p0; uint64_t c0_at, m_at; float hz, want, pic; uint64_t maint, nudged; int bursts, burst, b_have, h[4], b_n0; uint64_t b_until; double b_ref, b_now, b_pic; float lo, hi, slo, shi, plo, phi; unity_hook_t hook; } unity_t;
void unity_reset(unity_t *u);
int  unity_step(unity_t *u, int pid, uint64_t now);
uint64_t unity_ask(int pid, uint64_t base, int *is_double);
int  unity_hold(int pid, uint64_t base, unity_hook_t *h);
void unity_release(int pid, unity_hook_t *h);
int  unity_right(int pid, uint64_t *at);
uint64_t unity_function(int pid, uint64_t base, const char *name);
void unity_off(unity_t *u, int pid);
