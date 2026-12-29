#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Builds the two graphics programs and the code that runs in the game, into src/gpu_bin.h."""
import os, re, subprocess, sys, tempfile
here = os.path.dirname(os.path.abspath(__file__)); t = tempfile.mkdtemp(); run = lambda *a: subprocess.run(a, check=True, capture_output=True, text=True).stdout
v = os.environ.get('LLVM', '-18')
run('llc' + v, '-mcpu=bonaire', '-O2', '-filetype=obj', here + '/sharp.ll', '-o', t + '/s.o')
def part(obj, sec, out): run('llvm-objcopy' + v, '-O', 'binary', '--only-section=' + sec, obj, out); return open(out, 'rb').read()
text = part(t + '/s.o', '.text', t + '/s.bin'); sym = {m[1]: (int(m[0], 16), int(m[2] or '0', 16)) for m in []}
for l in run('llvm-readelf' + v, '-s', t + '/s.o').splitlines():
    w = l.split()
    if len(w) == 8 and w[7] in ('copy', 'sharp'): sym[w[7]] = (int(w[1], 16), int(w[2], 0))
def prog(n):
    a, k = sym[n]; c = text[a:a + k]; assert c[-4:] == bytes.fromhex('000081bf'), n
    c += b'\0' * (-len(c) % 16); return c + b'OrbShdr' + bytes([0]) + bytes(20)             # the mark finished programs carry
copy, sharp = prog('copy'), prog('sharp'); assert len(copy) < 0x400 and len(sharp) < 0x800 and sharp.count(bytes.fromhex('52b85e3f')) == 1
def code(n):
    run('clang' + v, '-O2', '-ffreestanding', '-fno-stack-protector', '-fno-asynchronous-unwind-tables', '-fpic', '-mno-red-zone', '-fno-builtin', '-mno-sse', '-fno-jump-tables', '-Wall', '-Wextra', '-c', here + '/%s.c' % n, '-o', t + '/b.o')
    run('ld.lld' + v if os.path.exists('/usr/bin/ld.lld' + v) else 'ld', '-Ttext=0', '--oformat=binary', '-o', t + '/b.bin', '-T', here + '/blob.ld', t + '/b.o')
    rel = run('llvm-readelf' + v, '-r', t + '/b.o'); assert 'R_X86_64_64' not in rel and 'GOT' not in rel, rel
    return open(t + '/b.bin', 'rb').read()
blob, reg = code('blob'), code('reg'); assert len(blob) < 0x4000 and len(reg) < 256
for x in ('8877665544332211', 'ffeeddccbbaa9910'): assert reg.count(bytes.fromhex(x)) == 1, x
out = '/* made by gpu/build.py */\n#include <stdint.h>\n' + ''.join('static const uint8_t %s[] = {%s};\n' % (n, ','.join(map(str, b))) for n, b in (('gpu_copy', copy), ('gpu_sharp', sharp), ('gpu_blob', blob), ('gpu_reg', reg)))
open(here + '/../src/gpu_bin.h', 'w').write(out); print('copy', len(copy), 'sharp', len(sharp), 'blob', len(blob), 'reg', len(reg))
