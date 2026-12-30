/* SPDX-License-Identifier: GPL-3.0-or-later
 * In place of two functions a PS5 game imports, from its start on. One writes
 * down which pictures the game shows, the other counts those it hands over and
 * makes a call for the host if there is one to make. The odd numbers are changed
 * for the real addresses when this is copied to the end of the game's code. */
#include "blob5.h"
__asm__(".section .text.entry,\"ax\",@progbits\n jmp reg\n .p2align 4\n jmp flip\n .previous\n");
#define ADDRESS(v, n) __asm__("movabs $" n ", %0" : "=r"(v))

__attribute__((used, visibility("hidden"))) int reg(int h, int set, int start, const pic5_t *p, int num, const attr5_t *at, int category, void *option) {
  rec5_t *r; uint64_t real; ADDRESS(r, "0x1122334455667788"); ADDRESS(real, "0x1099aabbccddeeff");
  int again = !p || !at;
  if(!again) {
    const uint64_t *x = (const uint64_t *)&r->attr, *y = (const uint64_t *)at; uint64_t diff = 0;
    _Pragma("clang loop unroll(disable)") for(int i = 0; i < 6; i++) diff |= x[i] ^ y[i];
    again = r->num && (r->handle != h || !start);        /* new ones in place of the old */
    r->gen++;
    if(again) {
      if(r->unreg) { ((int (*)(int, int))r->unreg)(h, SET5); r->unreg = 0; }        /* ours were made to go with the old ones */
      _Pragma("clang loop unroll(disable)") for(int i = 0; i < PIC5; i++) r->buf[i] = 0;
      r->num = r->odd = 0;
    }
    if(!r->num) { volatile uint64_t *a = (uint64_t *)&r->attr; _Pragma("clang loop unroll(disable)") for(int i = 0; i < 10; i++) a[i] = ((const uint64_t *)at)[i]; r->handle = h; r->category = category; }
    else if(diff || r->category != category) r->odd |= ODD_KINDS;
    if(option) r->odd |= ODD_OPTION;
    if(at->dcc) r->odd |= ODD_DCC;
    if(set < 0 || set >= SET5 || start < 0 || num < 1 || start + num > PIC5) r->odd |= ODD_NUMBER;
    else _Pragma("clang loop unroll(disable)") for(int i = 0; i < num; i++) {
      r->buf[start + i] = p[i].data; if(p[i].meta) r->odd |= ODD_DCC;
      if(r->num < (uint32_t)(start + i + 1)) r->num = (uint32_t)(start + i + 1);
    }
  }
  return ((int (*)(int, int, int, const pic5_t *, int, const attr5_t *, int, void *))real)(h, set, start, p, num, at, category, option);
}

__attribute__((used, visibility("hidden"))) uint64_t flip(uint64_t *dcb, uint32_t handle, int idx, uint32_t mode, int64_t arg) {
  rec5_t *r; uint64_t real; ADDRESS(r, "0x1122334455667788"); ADDRESS(real, "0x1088776655443322");
  __atomic_fetch_add(&r->seen, 1, __ATOMIC_RELAXED);
  if(__atomic_load_n(&r->armed, __ATOMIC_ACQUIRE) && __atomic_exchange_n(&r->armed, 0, __ATOMIC_ACQ_REL)) {
    r->ret = ((uint64_t (*)(uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t))r->fn)(r->a[0], r->a[1], r->a[2], r->a[3], r->a[4], r->a[5]);
    __atomic_store_n(&r->done, 1, __ATOMIC_RELEASE);
  }
  return ((uint64_t (*)(uint64_t *, uint32_t, int, uint32_t, int64_t))real)(dcb, handle, idx, mode, arg);
}
