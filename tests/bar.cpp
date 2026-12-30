// SPDX-License-Identifier: GPL-3.0-or-later
// The place in the system's screen where the counter goes in, with what a real console (14.23) had there.
#include "prefbar/shellui_hook_protocol.hpp"
#include <cstdio>
#include <cstring>
#include <sys/mman.h>
using namespace prefbar;
static int bad, calls[2];
static void ok(const char *n, bool y) { bad += !y; std::printf("%s%s\n", y ? "ok    " : "FAIL  ", n); }
static void other(void *) { calls[0]++; }
static void (*before)(void *);
static void ours(void *i) { calls[1]++; before(i); }
static ShellUiHookRequest make(const std::uint8_t *e, std::uint64_t method, std::uint64_t hook) {
  ShellUiHookRequest r{}; std::size_t o = shellui_hook_chain_offset(e);
  r.pid = 59; r.method_address = method; r.hook_address = hook; r.displaced_size = 14; r.nonce = 7;
  std::memcpy(r.expected, e, 16); std::memcpy(r.desired, e, 16); std::memcpy(&r.original_call_address, e + o, 8); std::memcpy(r.desired + o, &hook, 8);
  r.checksum = shellui_hook_request_checksum(r); return r;
}
int main() {
  const std::uint8_t real[16] = {0x49, 0xbb, 0xe7, 0xbd, 0x54, 0x46, 0x02, 0, 0, 0, 0x41, 0xff, 0xe3, 0x90, 0x75, 0xf0}, plain[16] = {0x55, 0x48, 0x8b, 0xec, 0x48, 0x83, 0xec, 0x20, 0x48, 0x89, 0x5d, 0xf8, 0x4c, 0x89, 0x75, 0xf0};
  ok("counter: another one is recognised", shellui_hook_chain_offset(real) == 2 && shellui_hook_chain_offset(plain) == 0);
  auto r = make(real, 0x82ae5f6f0, 0x271828000); ok("... going before it is accepted", shellui_hook_request_is_valid(r, 59) && r.original_call_address == 0x24654bde7);
  r.desired[13] = 0xcc; r.checksum = shellui_hook_request_checksum(r); ok("... changing anything but the address is not", !shellui_hook_request_is_valid(r, 59));
  r = make(real, 0x82ae5f6f0, 0x271828000); r.original_call_address++; r.checksum = shellui_hook_request_checksum(r); ok("... nor losing the other one", !shellui_hook_request_is_valid(r, 59));
  auto *m = static_cast<std::uint8_t *>(mmap(nullptr, 4096, 7, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0)); std::memcpy(m, real, 16); void (*f)(void *) = other; std::memcpy(m + 2, &f, 8);
  reinterpret_cast<void (*)(void *)>(m)(nullptr); before = f; f = ours; std::memcpy(m + shellui_hook_chain_offset(m), &f, 8); reinterpret_cast<void (*)(void *)>(m)(nullptr);
  ok("... both are called, each once", calls[0] == 2 && calls[1] == 1);
  return bad != 0;
}
