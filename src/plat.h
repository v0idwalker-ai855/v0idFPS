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
typedef struct { int pid; char tid[10]; uint32_t run; } proc_t;             /* run: which program of it */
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
int      plat_other_hz(void);                        /* 1 = ps5-force-120hz is running, 2 = ps-patch-system, 3 = one of the two or something like them, 0 = none. Only looks at the list of processes */
int      plat_allow_120(int pid, const char *tid);          /* the system's own note about a running game gets the word that says it may have 120 Hz. 1 = it has it, 0 = left as it was, the log says why */
int      plat_shell(uint64_t *base, uint64_t *size);       /* the system's own shell, 0 = not found */
int      plat_shell_open(int pid, uint64_t from, uint64_t n);      /* its code may be read, 0 = done */
uint32_t plat_fw(void);
int      plat_app_words(int pid, uint32_t *out, int n);     /* what the system knows about a game, as it is, for the log. 0 = nothing */
int      plat_held(int pid);                         /* 1 = stopped, by us or by somebody else, 0 = not, -1 = unknown */
void     plat_freeze(int pid, int on);               /* safe.c, like all of these: */
long long booted(void);                              /* when the console was started */
enum { NOTE_FG, NOTE_START, NOTE_RUN, NOTE_VRR, NOTES };
void     note_set(int k, const char *tid);           /* on the disk while it lasts, "" = over */
int      note_lost(int k, char tid[10]);             /* 1 = still there from before the console was started; it is gone then */
int      log_keep(char *last, size_t n);             /* before anything is logged */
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

/* May a process of this name be a game? Its first program is eboot.bin: 1. One that this starts in its place may be called anything: 2 if it is a program
 * of the kind that payloads are as well, then it has to be certain that the first one is gone. 0: of the system, or something else */
static inline int plat_game_file(const char *n) {
  const char *dot = 0; if(!n || !n[0] || ((n[0] | 32) == 's' && (n[1] | 32) == 'c' && (n[2] | 32) == 'e')) return 0;
  for(const char *c = n; *c; c++) if(*c == '.') dot = c + 1;
  return !dot ? 0 : (dot[0] == 'b' && dot[1] == 'i' && dot[2] == 'n') || (dot[0] == 's' && dot[1] == 'e' && dot[2] == 'l') ? 1 : dot[0] == 'e' && dot[1] == 'l' && dot[2] == 'f' ? 2 : 0;
}
