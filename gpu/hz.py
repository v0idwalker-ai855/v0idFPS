#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Builds gpu/hz.c, which runs in the game, into src/hz_bin.h. The same way as code() in build.py."""
import os, subprocess, tempfile
here = os.path.dirname(os.path.abspath(__file__)); t = tempfile.mkdtemp(); run = lambda *a: subprocess.run(a, check=True, capture_output=True, text=True).stdout
v = os.environ.get('LLVM', '-18')
run('clang' + v, '-Os', '-ffreestanding', '-fno-stack-protector', '-fno-asynchronous-unwind-tables', '-fpic', '-mno-red-zone', '-fno-builtin', '-mno-sse', '-fno-jump-tables', '-Wall', '-Wextra', '-Werror', '-c', here + '/hz.c', '-o', t + '/b.o')
run('ld.lld' + v if os.path.exists('/usr/bin/ld.lld' + v) else 'ld', '-Ttext=0', '--oformat=binary', '-o', t + '/b.bin', '-T', here + '/blob.ld', t + '/b.o')
rel = run('llvm-readelf' + v, '-r', t + '/b.o'); assert 'R_X86_64_64' not in rel and 'GOT' not in rel, rel
b = open(t + '/b.bin', 'rb').read(); assert len(b) <= 1528, len(b)
for i in range(10): assert b.count(bytes([i]) + bytes.fromhex('77665544332211')) == 1 or not i, i
open(here + '/../src/hz_bin.h', 'w').write('/* made by gpu/hz.py */\n#include <stdint.h>\nstatic const uint8_t gpu_hz[] = {%s};\n' % ','.join(map(str, b))); print('hz', len(b))
