/* SPDX-License-Identifier: GPL-3.0-or-later
 * What the rest of the program needs from the machine it runs on: the console
 * (plat_ps5.c) or the pretend one of the tests (../tests/plat_host.c). */
#pragma once
#include <stddef.h>
#include <stdint.h>
#define P_R 1
#define P_W 2
#define P_X 4
typedef struct { uint64_t start, end; int prot; } vma_t;
typedef struct { int pid; char tid[10]; } proc_t;
void     plat_log(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
void     plat_log_sync(void);                        /* what was logged is on the disk, even if the console goes off */
void     plat_notify(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
void     plat_banner(const char *text);              /* the same, exactly as it is */
/* a notice on the screen only if they were turned on; plat_notify is for what cannot wait */
#define plat_say(...) do { if(g_notices) plat_notify(__VA_ARGS__); else plat_log(__VA_ARGS__); } while(0)
int      plat_open_page(void);                       /* this program's page, on top of the game */
void     plat_start(void);
void     plat_temps(int *cpu, int *gpu);              /* -1 = unknown */
int      plat_temp(void);                            /* the hotter one of the two chips, in degrees, -1 = unknown */
uint64_t plat_ms(void);
int      plat_lang(void);                            /* language of the system, its own number, -1 = unknown */
int      plat_procs(proc_t *out, int max);          /* processes of games */
int      plat_alive(int pid);
void     plat_freeze(int pid, int on);
uint64_t plat_module(int pid, const char *name);     /* base address, 0 = not loaded */
int      plat_in_module(int pid, uint64_t base, uint64_t va);   /* is this address part of the module loaded there */
uint64_t plat_top(int pid, uint64_t base);           /* where the module loaded there ends, 0 = not known */
uint64_t plat_symbol(int pid, const char *lib, const char *sym);
int      plat_vmas(int pid, vma_t *out, int max);
int      plat_read(int pid, uint64_t va, void *buf, size_t len);
/* Code. On 14.xx the code of games from the store or a disc is execute-only and
 * writing to it panics the console, so this refuses (-2) unless the segment can
 * really be read. */
int      plat_write_code(int pid, uint64_t va, const void *buf, size_t len);
int      plat_code_open(int pid, uint64_t va);        /* 1 = readable, so writable too */
int      plat_make_code(int pid, uint64_t va, size_t len);    /* memory we asked the game for ourselves becomes code */
int      plat_write_data(int pid, uint64_t va, const void *buf, size_t len); /* refuses code */
const char *plat_root(void);                         /* "" on the console */
