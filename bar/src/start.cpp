/* SPDX-License-Identifier: GPL-3.0-or-later
 * Puts the renderer of PrefBar into the system's own screen, then ends. v0idFPS
 * starts this when its counter is turned on, and sends the text to be shown. */
#include "ps5_injection.hpp"
#include "ps5_platform.hpp"
#include <cstdio>
#include <sys/stat.h>
#include <unistd.h>

int main() {
  FILE *f; int same = 0; pid_t pid = -1;
  mkdir("/data/VoidFPS", 0777);
  if((f = std::fopen("/data/VoidFPS/bar.log", "w"))) std::fclose(f);
  for(int i = 0; i < 400 && same < 10; i++, usleep(50000)) {          /* half a second of the same process */
    pid_t p = prefbar::ps5::observe_shellui_pid();
    same = p > 0 && p == pid ? same + 1 : 0; pid = p;
  }
  bool ok = false;
  if(same >= 10) for(int i = 0; i < 40 && !(ok = prefbar::ps5::ensure_shellui_renderer()); i++) usleep(50000);
  return ok ? 0 : 1;
}
