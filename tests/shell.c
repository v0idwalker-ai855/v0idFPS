/* SPDX-License-Identifier: GPL-3.0-or-later
 * The system's shell, played: one piece of code that asks for what a game may do, as on system software 12.00 and later ("4"), or 7.xx ("3"). Prints the
 * words as they come out. */
#define _GNU_SOURCE
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>
static uint8_t info[0x400]; static int bad;
static int info4(const char *t, const void *a, const void *b, uint8_t *i) { (void)t; (void)a; (void)b; memset(i, 0, sizeof(info)); *(uint32_t *)(i + 0x21c) = 0x14; return bad; }
static int info3(const char *t, const void *a, uint8_t *i) { (void)t; (void)a; memset(i, 0, sizeof(info)); *(uint32_t *)(i + 0x274) = 0x14; return bad; }
int main(int c, char **v) {
  int four = c < 3 || v[2][0] == '4', twice = c > 2 && v[2][1] == '2', full = c > 2 && v[2][1] == 'f'; uint8_t *m = mmap(NULL, 0x40000, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
  memset(m, 0x90, full ? 0x40000 : 0x3f000);
  /* f(title, info): the places the patterns look at, with rbp as in the real one */
  static const uint8_t p4[] = {0x49, 0x8b, 0x55, 0x10, 0x48, 0x8b, 0xbd, 0xe0, 0xff, 0xff, 0xff, 0x48, 0x8b, 0x8d, 0xd8, 0xff, 0xff, 0xff, 0x48, 0x8d, 0x75, 0xf0, 0xe8, 0, 0, 0, 0, 0x41, 0x89, 0xc6};
  static const uint8_t p3[] = {0x49, 0x8b, 0x76, 0x10, 0x4c, 0x89, 0xef, 0x4c, 0x89, 0xe2, 0xe8, 0, 0, 0, 0, 0x85, 0xc0, 0x0f, 0x89, 0, 0, 0, 0};
  uint8_t *f = m + 0xfff0, *k = f, *w = m + 0x200;          /* across a border of 64 KB */
  static const uint8_t in4[] = {0x55, 0x48, 0x89, 0xe5, 0x41, 0x55, 0x41, 0x56, 0x48, 0x83, 0xec, 0x20, 0x49, 0x89, 0xe5, 0x48, 0x89, 0x7d, 0xe0, 0x48, 0x89, 0x75, 0xd8}, out4[] = {0x48, 0x83, 0xc4, 0x20, 0x41, 0x5e, 0x41, 0x5d, 0x5d, 0xc3};
  static const uint8_t in3[] = {0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x49, 0x89, 0xfd, 0x49, 0x89, 0xf4, 0x49, 0x89, 0xe6}, out3[] = {0x41, 0x5e, 0x41, 0x5d, 0x41, 0x5c, 0xc3};
#define PUT(x) (memcpy(k, x, sizeof(x)), k += sizeof(x))
  int32_t d; uint8_t *call;
  w[0] = 0x48; w[1] = 0xb8; uint64_t to = four ? (uint64_t)info4 : (uint64_t)info3; memcpy(w + 2, &to, 8); w[10] = 0xff; w[11] = 0xe0;
  if(four) { PUT(in4); call = k + 22; PUT(p4); PUT(out4); } else { PUT(in3); call = k + 10; PUT(p3); PUT(out3); }
  d = (int32_t)(w - call - 5); memcpy(call + 1, &d, 4);
  if(twice) memcpy(m + 0x20000, p4, sizeof(p4));
  char n[300]; snprintf(n, sizeof(n), "%s/shell", v[1]); FILE *o = fopen(n, "w"); fprintf(o, "%d %llx 40000\n", getpid(), (unsigned long long)m); fclose(o); puts("ready"); fflush(stdout);
  while(fgets(n, sizeof(n), stdin)) { n[strcspn(n, "\n")] = 0; bad = n[0] == '-' ? -1 : 0; int r = ((int (*)(const char *, uint8_t *))f)(n + (n[0] == '-'), info); printf("%d 0x%x\n", r, *(uint32_t *)(info + (four ? 0x21c : 0x274))); fflush(stdout); }
  return 0;
}
