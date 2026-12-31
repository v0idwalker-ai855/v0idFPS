/* SPDX-License-Identifier: GPL-3.0-or-later
 * New versions. The page gets them from the repository of v0idFPS, over HTTPS,
 * when its owner presses the button; this program only checks what it is given
 * and hands it to the loader that started it. A copy is kept, so that an older
 * file sent after a restart of the console starts the new version instead.
 * To go back to an older one, delete update.txt and send the older file. */
#include <arpa/inet.h>
#include <netinet/in.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
#include "main.h"
#include "plat.h"
#include "update.h"

int newer(const char *a, const char *b) {
  int x = 0, y = 0, z = 0, u = 0, v = 0, w = 0;          /* 0.58 or 1.0.0 */
  if(sscanf(a, "%d.%d.%d", &x, &y, &z) < 2 || sscanf(b, "%d.%d.%d", &u, &v, &w) < 2) return 0;
  return x != u ? x > u : y != v ? y > v : z > w;
}

static uint32_t ror(uint32_t v, int n) { return v >> n | v << (32 - n); }
static void block(uint32_t h[8], const uint8_t *p) {
  static const uint32_t K[64] = {
    0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
    0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
    0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
    0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2};
  uint32_t w[64], s[8];
  for(int i = 0; i < 16; i++) w[i] = (uint32_t)p[4 * i] << 24 | (uint32_t)p[4 * i + 1] << 16 | (uint32_t)p[4 * i + 2] << 8 | p[4 * i + 3];
  for(int i = 16; i < 64; i++) w[i] = w[i - 16] + (ror(w[i - 15], 7) ^ ror(w[i - 15], 18) ^ w[i - 15] >> 3) + w[i - 7] + (ror(w[i - 2], 17) ^ ror(w[i - 2], 19) ^ w[i - 2] >> 10);
  memcpy(s, h, 32);
  for(int i = 0; i < 64; i++) {
    uint32_t a = s[7] + (ror(s[4], 6) ^ ror(s[4], 11) ^ ror(s[4], 25)) + ((s[4] & s[5]) ^ (~s[4] & s[6])) + K[i] + w[i];
    uint32_t b = (ror(s[0], 2) ^ ror(s[0], 13) ^ ror(s[0], 22)) + ((s[0] & s[1]) ^ (s[0] & s[2]) ^ (s[1] & s[2]));
    memmove(s + 1, s, 28); s[4] += a; s[0] = a + b;
  }
  for(int i = 0; i < 8; i++) h[i] += s[i];
}
void sha256(const uint8_t *b, size_t n, char hex[65]) {
  uint32_t h[8] = {0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19};
  uint8_t t[128] = {0}; size_t k = n / 64 * 64, r = n - k, m = r < 56 ? 64 : 128;
  for(size_t i = 0; i < k; i += 64) block(h, b + i);
  memcpy(t, b + k, r); t[r] = 0x80;
  for(int i = 0; i < 8; i++) t[m - 1 - (size_t)i] = (uint8_t)((uint64_t)n * 8 >> 8 * i);
  for(size_t i = 0; i < m; i += 64) block(h, t + i);
  for(int i = 0; i < 8; i++) snprintf(hex + 8 * i, 9, "%08x", h[i]);
}

static void where(char *p, size_t n, const char *f) { snprintf(p, n, "%s/data/VoidFPS/%s", plat_root(), f); }

static int whole(const char *name, const void *b, size_t n) {
  char p[256], q[272]; where(p, sizeof(p), name); snprintf(q, sizeof(q), "%s.new", p);
  FILE *f = fopen(q, "wb"); if(!f) return -1;
  int ok = fwrite(b, 1, n, f) == n; if(fclose(f)) ok = 0;
  if(ok && !rename(q, p)) return 0;
  unlink(q); return -1;
}

static int note_down(const char *ver, const char *sha, int good) {
  char t[128]; int n = snprintf(t, sizeof(t), "%s %s %d\n", ver, sha, good);
  return whole("update.txt", t, (size_t)n);
}
static int noted(char ver[16], char sha[65], int *good) {
  char p[256]; where(p, sizeof(p), "update.txt");
  FILE *f = fopen(p, "r"); if(!f) return 0;
  int k = fscanf(f, "%15s %64s %d", ver, sha, good); fclose(f);
  return k == 3;
}

/* To the program that starts payloads, on this same console. */
int loader_send(const uint8_t *b, size_t n) {
  int s = socket(AF_INET, SOCK_STREAM, 0), ok = 0; struct sockaddr_in a = {0}; struct timeval tv = {10, 0};
  if(s < 0) return -1;
  a.sin_family = AF_INET; a.sin_port = htons((uint16_t)(getenv("VF_LOADER") ? atoi(getenv("VF_LOADER")) : 9021)); a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
  if(!connect(s, (struct sockaddr *)&a, sizeof(a))) {
    while(n) { ssize_t k = send(s, b, n, 0); if(k <= 0) break; b += k; n -= (size_t)k; }
    ok = !n; shutdown(s, SHUT_WR);
  }
  close(s);
  return ok ? 0 : -1;
}

static int is_payload(const uint8_t *b, size_t n) { return n > 0x4000 && n <= UPDATE_MAX && !memcmp(b, "\x7f" "ELF\x02\x01", 6) && b[18] == 62 && !b[19]; }

const char *update_take(const uint8_t *b, size_t n, const char *ver, const char *sha) {
  char h[65];
  if(!newer(ver, VERSION)) return "not newer";
  if(!is_payload(b, n)) return "not a payload";
  sha256(b, n, h);
  if(strcmp(h, sha)) return "damaged on the way";
  plat_log("update: %s, %zu bytes, checked", ver, n);
  if(whole("update.elf", b, n) || note_down(ver, sha, 0)) plat_log("update: could not be kept, it lasts until the next restart");
  return loader_send(b, n) ? "no loader on port 9021" : NULL;
}

int update_kept(void) {
  char ver[16], sha[65], h[65], p[256]; int good = 0, done = 0;
  if(!noted(ver, sha, &good) || !good || !newer(ver, VERSION)) return 0;
  where(p, sizeof(p), "update.elf");
  FILE *f = fopen(p, "rb"); uint8_t *b = f ? malloc(UPDATE_MAX) : NULL;
  if(b) {
    size_t n = fread(b, 1, UPDATE_MAX, f);
    if(is_payload(b, n)) { sha256(b, n, h); done = !strcmp(h, sha) && !loader_send(b, n); }
  }
  free(b); if(f) fclose(f);
  plat_log("update: %s was kept, %s", ver, done ? "started instead of this one" : "but could not be started");
  return done;
}

void update_good(void) {
  char ver[16], sha[65]; int good = 0;
  if(noted(ver, sha, &good) && !good && !strcmp(ver, VERSION)) { note_down(ver, sha, 1); plat_log("update: %s runs well, kept for the next start", ver); }
}
