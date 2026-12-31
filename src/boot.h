/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
enum { BOOT_OFF, BOOT_ON, BOOT_NONE, BOOT_LISTOFF, BOOT_FAIL, BOOT_TAKEN };
extern int g_boot, g_boot_state;      /* wanted: started by itself after each jailbreak; BOOT_* */
void boot_check(int now);             /* on its own: at the start with some patience, or right now */
