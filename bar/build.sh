#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# bar/src -> bar/bar.elf, which is in the repository. Needs the C++ library of the SDK (its libcxx.sh).
set -e; cd "$(dirname "$0")"; B=$(mktemp -d); trap 'rm -rf "$B"' EXIT; X="$PS5_PAYLOAD_SDK/bin/prospero-clang"
F="-DPS5 -fPIC -march=znver2 -O2 -ffunction-sections -fdata-sections -Iinclude -Isrc -Isrc/compat -Isrc/shellui_payload"
for f in src/shellui_payload/prefbar_shellui.cpp src/shellui_payload/prefbar_shellui_entry.cpp; do "$X++" -std=gnu++20 $F -fvisibility=hidden -c $f -o "$B/r_$(basename $f).o"; done
"$X++" -shared "$B"/r_*.o -o "$B/screen.elf" -Wl,--gc-sections -Wl,-Bsymbolic -Wl,-e,elf_main -Wl,-soname,libPrefBar_ShellUI.so -Wl,--unresolved-symbols=ignore-all -Wl,-z,now -Wl,--hash-style=sysv -lkernel_sys -lSceLibcInternal -lSceNet
"$PS5_PAYLOAD_SDK/bin/prospero-strip" --strip-unneeded "$B/screen.elf"
python3 embed_binary.py "$B/screen.elf" "$B/screen.cpp"
for f in src/*.cpp "$B/screen.cpp"; do "$X++" -std=gnu++20 $F -fPIE -c "$f" -o "$B/c_$(basename "$f").o"; done
for f in src/compat/pt.c src/stable_elfldr_bridge.c; do "$X" $F -fPIE -c $f -o "$B/c_$(basename $f).o"; done
"$X++" -Wl,--gc-sections "$B"/c_*.o -o bar.elf -lkernel_sys -lSceLibcInternal -lSceSystemService
"$PS5_PAYLOAD_SDK/bin/prospero-strip" --strip-unneeded bar.elf; ls -l bar.elf
