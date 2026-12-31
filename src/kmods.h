/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stddef.h>
#include <stdint.h>
/* The libraries of a running game, from the system's own list. */
typedef int kread_t(uint64_t at, void *to, size_t n);            /* 0 = read */
typedef struct { uint64_t obj, handle, base, size; char name[64]; void *sym; uint64_t symn; char *str; uint64_t strn; int bad; } kmod_t;
#define KMODS 512
typedef struct { int pid, n; uint64_t first, when; kmod_t m[KMODS]; } kmods_t;
void kmods_forget(kmods_t *k);
/* Goes through the list that begins at *head. Leaves what was known if anything looks wrong. 0 = done */
int kmods_walk(kmods_t *k, uint64_t head, kread_t *rd);
uint64_t kmods_base(const kmod_t *m);                            /* where it begins, 0 = not loaded */
uint64_t kmods_top(const kmod_t *m, const uint64_t *ends, int n);      /* where it ends, 0 = not certain */
const kmod_t *kmods_find(const kmods_t *k, const char *name);
uint64_t kmods_symbol(kmods_t *k, const char *lib, const char *nid, kread_t *rd);
int kmods_kernel(uint64_t a, size_t n);                          /* may be an address of the system's */
/* Writing into a game, see kmods.c. ok: it is there and not ending; get, put: through the debug interface; where: which kernel address its memory has */
typedef struct {
  int (*ok)(int pid); int (*get)(int pid, uint64_t va, void *to, size_t n); int (*put)(int pid, uint64_t va, const void *b, size_t n);
  int (*where)(int pid, uint64_t va, uint64_t *at, size_t *len); kread_t *kget; int (*kput)(uint64_t at, const void *b, size_t n);
} kput_t;
#define KPUT_OTHER -3
int kput(const kput_t *io, int pid, const void *b, uint64_t va, size_t n);       /* 0 = written, KPUT_OTHER = something else lies there */
