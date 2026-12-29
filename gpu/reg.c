/* SPDX-License-Identifier: GPL-3.0-or-later
 * In place of sceVideoOutRegisterBuffers: writes down which pictures the game
 * shows and how they are laid out. The two odd numbers are changed for the real
 * addresses when this is copied into the game. */
#include "blob.h"
__attribute__((section(".text.entry"), used))
int reg(int h, int start, const uint64_t *a, int num, const vattr_t *at) {
  uint64_t k, real;
  __asm__("movabs $0x1122334455667788, %0" : "=r"(k)); __asm__("movabs $0x1099aabbccddeeff, %0" : "=r"(real));
  rec_t *r = (rec_t *)k;
  for(int i = 0; i < num && start >= 0 && start + i < 16; i++) { r->buf[start + i] = a[i]; if(r->num < (uint32_t)(start + i + 1)) r->num = (uint32_t)(start + i + 1); }
  if(at) {
    const uint32_t *x = (const uint32_t *)&r->attr, *y = (const uint32_t *)at; uint32_t diff = 0;
    _Pragma("clang loop unroll(disable)") for(int i = 0; i < 7; i++) diff |= x[i] ^ y[i];
    r->set = r->set && diff ? 2 : r->set ? r->set : 1;
    r->attr = *at;
  }
  return ((int (*)(int, int, const uint64_t *, int, const vattr_t *))real)(h, start, a, num, at);
}
