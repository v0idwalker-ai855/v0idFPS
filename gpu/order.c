/* SPDX-License-Identifier: GPL-3.0-or-later
 * Runs inside the game, in place of sceGnmSubmitCommandBuffers. For games that
 * can freeze above 30: their drawing and the work beside it wait for each other
 * with the same numbers in every picture. When the next picture is handed over
 * while the last is still drawn, one side finds an old number and goes on too
 * early, and then both wait for ever.
 *
 * Such a list begins with the chip's own word that all before it is done. So
 * once it is handed over this waits until that word is there, and only then does
 * the game go on to the work beside it. Found out by theghostonline
 * (RDR2-PS5-PORT, src/order.h) at one place of one version; here it is the
 * system's function, so nothing has to be known about the version.
 * If the word does not come three times, it is a list of another kind: no more waiting. */
#include "order.h"
#define ST(x) (*(volatile uint64_t *)(s + offsetof(order_t, x)))
#define ST4(x) (*(volatile uint32_t *)(s + offsetof(order_t, x)))
int order(uint32_t n, uint32_t *const *lists, const uint32_t *sizes, void *more, void *more_sizes) {
  uint64_t s; __asm__("movabs $0x1122334455667788, %0" : "=r"(s));
  volatile uint32_t *word = 0; uint32_t want = 0;
  if(n && lists && sizes && ST4(go) && ST4(late) < 3) {
    const uint32_t *p = lists[0]; uint32_t len = sizes[0] / 4; if(len > 64) len = 64;
    for(uint32_t i = 0; p && i + 5 < len; i += (p[i] >> 16 & 0x3fff) + 2) {
      if(p[i] >> 30 != 3) break;
      if((p[i] >> 8 & 0xff) != 0x47) continue;                        /* "write when done" */
      if(p[i + 1] == 0x504 && p[i + 3] >> 29 == 1) { word = (volatile uint32_t *)((uint64_t)(p[i + 3] & 0xffff) << 32 | p[i + 2]); want = p[i + 4]; }
      break;
    }
  }
  int r = ((int (*)(uint32_t, uint32_t *const *, const uint32_t *, void *, void *))ST(submit))(n, lists, sizes, more, more_sizes);
  if(word && !r) {
    ST4(seen)++; uint32_t k = 0;
    while((int32_t)(*word - want) < 0 && k < ORDER_MOST) { ((int (*)(uint32_t))ST(sleep))(50); k++; }
    if(k) ST4(waited)++;
    if(k == ORDER_MOST) ST4(late)++;
  }
  return r;
}
