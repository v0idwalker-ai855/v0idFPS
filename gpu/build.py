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
# the picture in between: C, compiled as usual, then made into programs
run('clang' + v, '-target', 'amdgcn--amdpal', '-mcpu=bonaire', '-nogpulib', '-O2', '-ffreestanding', '-Wall', '-Wextra', '-Wno-unused-parameter', '-S', '-emit-llvm', here + '/fg.c', '-o', t + '/fg.ll')
ll = open(t + '/fg.ll').read()
ll = re.sub(r'define hidden void @main_(\w+)\(i64 noundef (%\w+), i32 noundef (%\w+), i32 noundef (%\w+), i32 noundef (%\w+), ', r'define amdgpu_cs void @fg_\1(i64 inreg \2, i32 inreg \3, i32 inreg \4, i32 inreg \5, ', ll)
ll = ll.replace('"target-cpu"=', '"amdgpu-flat-work-group-size"="64,64" "amdgpu-waves-per-eu"="2,10" "amdgpu-num-vgpr"="128" "target-cpu"=')       # 64 at a time, up to 128 registers, nothing beside them
open(t + '/fg.ll', 'w').write(ll); run('llc' + v, '-mcpu=bonaire', '-O2', t + '/fg.ll', '-o', t + '/fg.s'); run('llc' + v, '-mcpu=bonaire', '-O2', '-filetype=obj', t + '/fg.ll', '-o', t + '/s.o')
FG = ('shrink', 'sweep', 'coarse', 'own', 'world', 'camera', 'share', 'closer', 'apart', 'cut', 'between'); FG5 = ('shrink', 'search', 'agree', 'cut', 'between', 'exact', 'quad'); text = part(t + '/s.o', '.text', t + '/s.bin'); asm = open(t + '/fg.s').read(); fg = b''; regs = ''
for l in run('llvm-readelf' + v, '-s', t + '/s.o').splitlines():
    w = l.split()
    if len(w) == 8 and w[7].startswith('fg_'): sym[w[7]] = (int(w[1], 16), int(w[2], 0))
assert not [l for l in run('llvm-readelf' + v, '-r', t + '/s.o').splitlines() if 'R_AMDGPU' in l]
for n in FG:
    a = asm[asm.index('\nfg_' + n + ':'):]; g = lambda what: int(re.search(r'; ' + what + r': (\d+)', a)[1])
    assert g('ScratchSize') == 0 and g('NumSgprs') <= 102 and g('NumVgprs') <= 128, (n, g('ScratchSize'), g('NumSgprs'), g('NumVgprs'))
    regs += '#define FG_%s 0x%x\n#define FG_%s_R %du\n' % (n.upper(), len(fg), n.upper(), (g('NumVgprs') + 3) // 4 - 1 | ((g('NumSgprs') + 7) // 8 - 1) << 6 | 0xc0 << 12 | 1 << 21)
    c = prog('fg_' + n); print(n, len(c), 'sgpr', g('NumSgprs'), 'vgpr', g('NumVgprs')); fg += c + b'\0' * (-len(c) % 256)
open(t + '/fg_regs.h', 'w').write(regs)
def code(n):
    run('clang' + v, '-O2', '-ffreestanding', '-fno-stack-protector', '-fno-asynchronous-unwind-tables', '-fpic', '-mno-red-zone', '-fno-builtin', '-mno-sse', '-fno-jump-tables', '-Wall', '-Wextra', '-I' + t, '-c', here + '/%s.c' % n, '-o', t + '/b.o')
    run('ld.lld' + v if os.path.exists('/usr/bin/ld.lld' + v) else 'ld', '-Ttext=0', '--oformat=binary', '-o', t + '/b.bin', '-T', here + '/blob.ld', t + '/b.o')
    rel = run('llvm-readelf' + v, '-r', t + '/b.o'); assert 'R_X86_64_64' not in rel and 'GOT' not in rel, rel
    return open(t + '/b.bin', 'rb').read()
blob, reg, order = code('blob'), code('reg'), code('order'); assert len(order) <= 512 and order.count(bytes.fromhex('8877665544332211')) == 1 and len(blob) < 0x4000 and len(fg) <= 0x9000 and len(reg) < 256
for x in ('8877665544332211', 'ffeeddccbbaa9910'): assert reg.count(bytes.fromhex(x)) == 1, x
out = '/* made by gpu/build.py */\n#include <stdint.h>\n' + ''.join('static const uint8_t %s[] = {%s};\n' % (n, ','.join(map(str, b))) for n, b in (('gpu_fg', fg), ('gpu_copy', copy), ('gpu_sharp', sharp), ('gpu_blob', blob), ('gpu_reg', reg), ('gpu_order', order)))
open(here + '/../src/gpu_bin.h', 'w').write(out); print('copy', len(copy), 'sharp', len(sharp), 'blob', len(blob), 'reg', len(reg))
# games made for the PS5: the same picture in between for its chip, 64 threads at a time, and the two parts that run in the game
run('clang' + v, '-target', 'amdgcn--amdpal', '-mcpu=gfx1013', '-mwavefrontsize64', '-mcumode', '-nogpulib', '-O2', '-ffreestanding', '-Wall', '-Wextra', '-S', '-emit-llvm', here + '/fg5.c', '-o', t + '/fg5.ll')
ll = open(t + '/fg5.ll').read()
ll, n = re.subn(r'define hidden void @main_(\w+)\(i64 noundef (%\w+), i32 noundef (%\w+), i32 noundef (%\w+), i32 noundef (%\w+), ', r'define amdgpu_cs void @fg5_\1(i64 inreg \2, i32 inreg \3, i32 inreg \4, i32 inreg \5, ', ll); assert n == len(FG5)
ll = ll.replace('"target-cpu"=', '"amdgpu-flat-work-group-size"="64,64" "amdgpu-waves-per-eu"="4,20" "amdgpu-num-vgpr"="128" "target-cpu"=')
open(t + '/fg5.ll', 'w').write(ll); gfx = ('llc' + v, '-mcpu=gfx1013', '-mattr=+wavefrontsize64,-wavefrontsize32,+cumode', '-O2', t + '/fg5.ll'); run(*gfx, '-o', t + '/fg5.s'); run(*gfx, '-filetype=obj', '-o', t + '/s.o')
text = part(t + '/s.o', '.text', t + '/s.bin'); asm = open(t + '/fg5.s').read(); fg5 = b''; regs = ''
for l in run('llvm-readelf' + v, '-s', t + '/s.o').splitlines():
    w = l.split()
    if len(w) == 8 and w[7].startswith('fg5_'): sym[w[7]] = (int(w[1], 16), int(w[2], 0))
assert not [l for l in run('llvm-readelf' + v, '-r', t + '/s.o').splitlines() if 'R_AMDGPU' in l]
for n in FG5:
    a = asm[asm.index('\nfg5_' + n + ':'):]; g = lambda what: int(re.search(r'; ' + what + r': (\d+)', a)[1])
    assert g('ScratchSize') == 0 and g('NumSgprs') <= 106 and g('NumVgprs') <= 128 and 'wave_id' not in a[:200], (n, g('ScratchSize'), g('NumSgprs'), g('NumVgprs'))
    regs += '#define FG5_%s 0x%x\n#define FG5_%s_R 0x%xu\n' % (n.upper(), len(fg5), n.upper(), (g('NumVgprs') + 3) // 4 - 1 | 7 << 6 | 0xc0 << 12 | 1 << 21 | 3 << 30)      # groups of 4; the rest as ViceTuner has it
    o, k = sym['fg5_' + n]; c = text[o:o + k]; assert c.count(bytes.fromhex('000081bf')) >= 1
    print(n, 'gfx1013', len(c), 'sgpr', g('NumSgprs'), 'vgpr', g('NumVgprs')); fg5 += c + bytes.fromhex('00009fbf') * 64; fg5 += b'\0' * (-len(fg5) % 256)          # s_code_end: the chip reads ahead
open(t + '/fg5_regs.h', 'w').write(regs)
blob5, hook5 = code('blob5'), code('hook5'); assert len(blob5) < 0x4000 and len(fg5) <= 0x7000 and len(hook5) <= 1024
for x, k in (('8877665544332211', 2), ('ffeeddccbbaa9910', 1), ('2233445566778810', 1)): assert hook5.count(bytes.fromhex(x)) == k, x
open(here + '/../src/gpu5_bin.h', 'w').write('/* made by gpu/build.py */\n#include <stdint.h>\n' + regs + ''.join('static const uint8_t %s[] = {%s};\n' % (n, ','.join(map(str, b))) for n, b in (('gpu_fg5', fg5), ('gpu_blob5', blob5), ('gpu_hook5', hook5)))); print('fg5', len(fg5), 'blob5', len(blob5), 'hook5', len(hook5))
