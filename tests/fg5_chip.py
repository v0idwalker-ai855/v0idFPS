#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""The finished programs of gpu/fg5.c (the very bytes in src/gpu5_bin.h), run one instruction after the other as the
graphics chip of the PS5 would, 64 threads at a time, and compared with the same lines run on the processor
(tests/fg5_game.c). Also counts what they do for a picture and says roughly how long that takes.
What it cannot tell: how pictures lie in memory, what the chip does beside them, how long that really is.
  fg5_chip.py           compare          fg5_chip.py cost     what a picture costs
Needs numpy and LLVM 18 with AMDGPU."""
import ctypes, os, re, struct, subprocess, sys, tempfile
import numpy as np
np.seterr(all='ignore'); here = os.path.dirname(os.path.abspath(__file__)); V = os.environ.get('LLVM', '-18'); U = np.uint32; I = np.int32; F = np.float32; Q = np.uint64
BASE, TAB, MEM = 0x10000, 0x200000000, 0x300000000

def header():
    t = open(here + '/../src/gpu5_bin.h').read(); d = {m[1]: int(m[2].rstrip('u'), 16) for m in re.finditer(r'#define (\w+) (0x[0-9a-f]+u?)', t)}
    return d, bytes(map(int, re.search(r'gpu_fg5\[\] = \{([^}]*)\}', t)[1].split(',')))
def disassemble(code):
    t = tempfile.mkdtemp(); open(t + '/c.bin', 'wb').write(code); open(t + '/c.s', 'w').write('.text\nx:\n.incbin "%s/c.bin"\n' % t)
    subprocess.check_call(['llvm-mc' + V, '-triple=amdgcn', '-mcpu=gfx1013', '-mattr=+wavefrontsize64,-wavefrontsize32', '-filetype=obj', t + '/c.s', '-o', t + '/c.o'])
    s = subprocess.check_output(['llvm-objdump' + V, '-d', '--mcpu=gfx1013', '--mattr=+wavefrontsize64,-wavefrontsize32', t + '/c.o'], text=True); at = {}
    for l in s.splitlines():
        m = re.match(r'\s+(\w+)\s*(.*?)\s*// ([0-9A-F]+): ([0-9A-F ]+)(<.*>)?', l)
        if m: at[int(m[3], 16)] = (m[1], m[2], 4 * len(m[4].split()), int(re.search(r'\+0x([0-9a-f]+)', m[5])[1], 16) if m[5] and '+' in m[5] else 0 if m[5] else None)
    return at

fl = lambda a: a.view(F)
def bits(x): return np.asarray(x, F).view(U)
def mask(b): return int(np.packbits(b, bitorder='little').view(Q)[0])
def lanes(m): return np.unpackbits(np.array([m & (1 << 64) - 1], Q).view(np.uint8), bitorder='little').astype(bool)
CMP = {'lt': np.less, 'le': np.less_equal, 'gt': np.greater, 'ge': np.greater_equal, 'eq': np.equal, 'ne': np.not_equal, 'lg': np.not_equal, 'nlt': lambda a, b: ~(a < b), 'ngt': lambda a, b: ~(a > b), 'nle': lambda a, b: ~(a <= b), 'nge': lambda a, b: ~(a >= b), 'neq': lambda a, b: ~(a == b)}
def med3(a, b, c, hi, lo): return hi(lo(a, b), lo(hi(a, b), c))
s32 = lambda a: a.astype(I) if a.dtype != U else a.view(I)
VI = {'v_add_nc_u32': lambda a, b: a + b, 'v_sub_nc_u32': lambda a, b: a - b, 'v_subrev_nc_u32': lambda a, b: b - a, 'v_lshlrev_b32': lambda a, b: b << (a & 31), 'v_lshrrev_b32': lambda a, b: b >> (a & 31), 'v_and_b32': lambda a, b: a & b, 'v_or_b32': lambda a, b: a | b, 'v_xor_b32': lambda a, b: a ^ b,
  'v_ashrrev_i32': lambda a, b: (s32(b) >> (a & 31).astype(I)).view(U), 'v_min_i32': lambda a, b: np.minimum(s32(a), s32(b)).view(U), 'v_max_i32': lambda a, b: np.maximum(s32(a), s32(b)).view(U), 'v_min_u32': np.minimum, 'v_max_u32': np.maximum, 'v_mul_lo_u32': lambda a, b: a * b, 'v_mul_hi_u32': lambda a, b: (a.astype(Q) * b >> Q(32)).astype(U),
  'v_mul_u32_u24': lambda a, b: (a & 0xffffff) * (b & 0xffffff), 'v_mul_i32_i24': lambda a, b: ((s32(a << 8) >> 8) * (s32(b << 8) >> 8)).view(U), 'v_mul_lo_u16': lambda a, b: a * b & 0xffff, 'v_lshrrev_b16': lambda a, b: (b & 0xffff) >> (a & 15), 'v_lshlrev_b16': lambda a, b: b << (a & 15) & 0xffff, 'v_mov_b32': lambda a: a, 'v_not_b32': lambda a: ~a,
  'v_add3_u32': lambda a, b, c: a + b + c, 'v_lshl_add_u32': lambda a, b, c: (a << (b & 31)) + c, 'v_add_lshl_u32': lambda a, b, c: (a + b) << (c & 31), 'v_lshl_or_b32': lambda a, b, c: (a << (b & 31)) | c, 'v_and_or_b32': lambda a, b, c: a & b | c, 'v_or3_b32': lambda a, b, c: a | b | c, 'v_med3_i32': lambda a, b, c: med3(s32(a), s32(b), s32(c), np.maximum, np.minimum).view(U),
  'v_bfe_i32': lambda a, b, c: (s32(a << (32 - (b & 31) - (c & 31) & 31)) >> (32 - (c & 31)).astype(I)).view(U), 'v_bfe_u32': lambda a, b, c: a >> (b & 31) & ((U(1) << (c & 31)) - U(1)), 'v_mad_u32_u24': lambda a, b, c: (a & 0xffffff) * (b & 0xffffff) + c, 'v_mad_i32_i24': lambda a, b, c: ((s32(a << 8) >> 8) * (s32(b << 8) >> 8)).view(U) + c, 'v_xad_u32': lambda a, b, c: (a ^ b) + c, 'v_bfi_b32': lambda a, b, c: a & b | ~a & c, 'v_alignbit_b32': lambda a, b, c: (((a.astype(Q) << Q(32)) | b) >> (c & 31).astype(Q)).astype(U), 'v_min3_i32': lambda a, b, c: np.minimum(np.minimum(s32(a), s32(b)), s32(c)).view(U), 'v_max3_i32': lambda a, b, c: np.maximum(np.maximum(s32(a), s32(b)), s32(c)).view(U)}
def cvti(a): return np.where(np.isnan(a), 0, np.clip(np.trunc(a.astype(np.float64)), -2**31, 2**31 - 1)).astype(np.int64).astype(I).view(U)
VF = {'v_add_f32': lambda a, b: a + b, 'v_sub_f32': lambda a, b: a - b, 'v_subrev_f32': lambda a, b: b - a, 'v_mul_f32': lambda a, b: a * b, 'v_min_f32': np.fmin, 'v_max_f32': np.fmax, 'v_mul_legacy_f32': lambda a, b: np.where((a == 0) | (b == 0), F(0), a * b), 'v_floor_f32': np.floor, 'v_rcp_f32': lambda a: F(1) / a, 'v_sqrt_f32': np.sqrt, 'v_trunc_f32': np.trunc,
  'v_mad_f32': lambda a, b, c: a * b + c, 'v_fma_f32': lambda a, b, c: (a.astype(np.float64) * b + c).astype(F), 'v_madmk_f32': lambda a, k, b: a * k + b, 'v_madak_f32': lambda a, b, k: a * b + k, 'v_fmamk_f32': lambda a, k, b: (a.astype(np.float64) * k + b).astype(F), 'v_fmaak_f32': lambda a, b, k: (a.astype(np.float64) * b + k).astype(F), 'v_med3_f32': lambda a, b, c: med3(a, b, c, np.fmax, np.fmin), 'v_min3_f32': lambda a, b, c: np.fmin(np.fmin(a, b), c), 'v_max3_f32': lambda a, b, c: np.fmax(np.fmax(a, b), c)}
CV = {'v_cvt_f32_i32': lambda a: bits(s32(a).astype(F)), 'v_cvt_f32_u32': lambda a: bits(a.astype(F)), 'v_cvt_i32_f32': lambda a: cvti(fl(a)), 'v_cvt_u32_f32': lambda a: np.clip(np.nan_to_num(fl(a).astype(np.float64)), 0, 2**32 - 1).astype(np.int64).astype(U)}
CV.update({'v_cvt_f32_ubyte%d' % k: (lambda a, k=k: bits((a >> U(8 * k) & 255).astype(F))) for k in range(4)})
M64 = (1 << 64) - 1; M32 = (1 << 32) - 1; sg = lambda x, n=32: x - (1 << n) if x >> (n - 1) & 1 else x
class Chip:
    """pics: old, new, out as h x w x 3 (0..1), steps: 255 or 1023; mem: words"""
    def __init__(s, at, table, pics, mem, steps): s.at, s.table, s.pics, s.mem, s.steps, s.count, s.wrong = at, table, pics, mem, steps, {}, 0
    def lone(s, o):                                   # a scalar operand, 32 bits
        if o[0] == 's' and o[1].isdigit(): return s.s[int(o[1:])]
        if o in ('vcc_lo', 'vcc_hi'): return s.vcc >> (32 * (o == 'vcc_hi')) & M32
        if o in ('exec_lo', 'exec_hi'): return s.exec >> (32 * (o == 'exec_hi')) & M32
        if o in ('null', 'scc'): return s.scc if o == 'scc' else 0
        if 'm0' == o: return s.m0
        if '.' in o: return int(np.array(float(o), F).view(U))
        return int(o, 0) & M32
    def pair(s, o):
        if o == 'vcc': return s.vcc
        if o == 'exec': return s.exec
        if o[:2] == 's[': k = int(o[2:].split(':')[0]); return s.s[k] | s.s[k + 1] << 32
        return int(o, 0) & M64
    def to(s, o, v, two=0):
        if o == 'vcc': s.vcc = v & M64
        elif o == 'exec': s.exec = v & M64
        elif o == 'null': pass
        elif o == 'vcc_lo': s.vcc = s.vcc & M32 << 32 | v & M32
        elif o == 'vcc_hi': s.vcc = s.vcc & M32 | (v & M32) << 32
        elif o == 'm0': s.m0 = v & M32
        elif o[:2] == 's[': k = int(o[2:].split(':')[0]); s.s[k] = v & M32; s.s[k + 1] = v >> 32 & M32
        else: s.s[int(o[1:])] = v & M32
    def vec(s, o, f=0, sel=None):
        neg = mag = False
        if f:
            if o[0] == '-' and not o[1].isdigit(): neg = True; o = o[1:]
            if o[0] == '|': mag = True; o = o[1:-1]
        ext = o.startswith('sext(')
        if ext: o = o[5:-1]
        a = s.v[int(o[1:])].copy() if o[0] == 'v' and o[1].isdigit() else np.full(64, s.lone(o), U)
        if sel and sel != 'DWORD':
            w = 8 if sel[0] == 'B' else 16; a = a >> U(int(sel[-1]) * w) & U((1 << w) - 1)
            if ext: a = (s32(a << U(32 - w)) >> (32 - w)).view(U)
        if f:
            a = fl(a)
            if mag: a = np.abs(a)
            if neg: a = -a
        return a
    def put(s, o, v, e): k = int(o[1:]); s.v[k] = np.where(e, v, s.v[k])
    def group(s, start, arg, gx, gy, waves=(4, 20)):
        s.v = np.full((256, 64), 0xdeadbeef, U); s.s = [0xbadbad] * 128; s.vcc = 0; s.exec = M64; s.scc = 0; s.m0 = 0; s.v[0] = np.arange(64) % 8; s.v[1] = np.arange(64) // 8; s.s[0:5] = [TAB & M32, TAB >> 32, arg, gx, gy]; pc = start; n = 0
        while True:
            op, rest, size, target = s.at[pc]; pc += size; n += 1
            if n > 4000000: raise Exception('does not end')
            kind = 'image' if op.startswith('image') else 'global' if op.startswith('global') else op[0]; s.count[kind] = s.count.get(kind, 0) + 1
            if op == 's_endpgm': return
            r = s.do(op, rest, target)
            if r is not None: pc = r
    def do(s, op, rest, target):
        sel = dict(re.findall(r'(src\d_sel|dst_sel):(\w+)', rest)); clamp = ' clamp' in rest; om = {'mul:2': 2, 'mul:4': 4, 'div:2': .5}.get(next(iter(re.findall(r'(?:mul|div):\d', rest)), ''), 1)
        off = re.search(r'offset:(-?\d+)', rest); off = int(off[1]) if off else 0
        a = re.split(r',\s*(?![^\[]*\])', re.sub(r'\s+(clamp|mul:\d|div:\d|\w+_sel:.*|dmask:.*|offset:.*|unorm.*|glc|slc|dlc|dst_unused:.*)(?=\s|$).*', '', rest)) if rest else []; a = [x.strip() for x in a]
        b = re.sub(r'_(e32|e64|sdwa)$', '', op); e = lanes(s.exec)
        if op[:2] == 's_': return s.scalar(b, a, target, rest)
        srcs = lambda k, f=0: [s.vec(x, f, sel.get('src%d_sel' % i)) for i, x in enumerate(a[k:])]
        if b in VI or b in CV:
            r = VI[b](*srcs(1)) if b in VI else CV[b](*srcs(1)); r = np.asarray(r).astype(U)
            if b in CV and clamp: r = bits(np.clip(fl(r), 0, 1))
            d = sel.get('dst_sel', 'DWORD')
            if d != 'DWORD': w = 8 if d[0] == 'B' else 16; k = U(int(d[-1]) * w); old = s.v[int(a[0][1:])] if 'UNUSED_PRESERVE' in rest else 0 * r; m = U((1 << w) - 1) << k; r = old & ~m | (r << k) & m
            s.put(a[0], r, e)
        elif b in VF or b in ('v_fmac_f32', 'v_mac_f32'):
            x = srcs(1, 1); r = (x[0].astype(np.float64) * x[1] + fl(s.v[int(a[0][1:])])).astype(F) if b == 'v_fmac_f32' else x[0] * x[1] + fl(s.v[int(a[0][1:])]) if b == 'v_mac_f32' else VF[b](*x); r = np.asarray(r, F) * F(om)
            s.put(a[0], bits(np.where(np.isnan(r), 0, np.clip(r, 0, 1)).astype(F) if clamp else r), e)
        elif b == 'v_cndmask_b32': x = [s.vec(o, '|' in o or (o[0] == '-' and o[1] in 'v|s'), sel.get('src%d_sel' % i)) for i, o in enumerate(a[1:3])]; x = [q.view(U) for q in x]; s.put(a[0], np.where(lanes(s.pair(a[3])), x[1], x[0]), e)
        elif b.startswith('v_cmp'):
            _, c, how, ty = b.split('_'); x = srcs(1, ty[0] == 'f')
            if ty[0] == 'i': x = [s32(q) for q in x]
            m = mask(CMP[how](*x) & e)
            if c == 'cmpx': s.exec = m
            else: s.to(a[0], m)
        elif b in ('v_add_co_u32', 'v_add_co_ci_u32', 'v_sub_co_u32', 'v_sub_co_ci_u32'):
            c = lanes(s.pair(a[4])).astype(np.int64) if 'ci' in b else 0; x, y = s.vec(a[2]).astype(np.int64), s.vec(a[3]).astype(np.int64); t = x + y + c if 'add' in b else x - y - c; s.to(a[1], mask(((t < 0) | (t > M32)) & e)); s.put(a[0], (t & M32).astype(U), e)
        elif b in ('v_lshlrev_b64', 'v_mad_u64_u32', 'v_mad_i64_i32'):
            k = int(a[0][2:].split(':')[0])
            def two(o):
                if o[:2] == 'v[': j = int(o[2:].split(':')[0]); return s.v[j].astype(Q) | s.v[j + 1].astype(Q) << Q(32)
                return np.full(64, s.pair(o), Q)
            r = two(a[2]) << (s.vec(a[1]) & 63).astype(Q) if b == 'v_lshlrev_b64' else s.vec(a[2]).astype(Q) * s.vec(a[3]) + two(a[4]) if 'u64' in b else (s32(s.vec(a[2])).astype(np.int64) * s32(s.vec(a[3]))).view(Q) + two(a[4])
            s.put('v%d' % k, (r & Q(M32)).astype(U), e); s.put('v%d' % (k + 1), (r >> Q(32)).astype(U), e)
        elif b == 'v_readfirstlane_b32': s.to(a[0], int(s.vec(a[1])[np.argmax(e) if e.any() else 0]))
        elif b == 'v_nop': pass
        elif op.startswith('image'):
            m = re.match(r'(v\d+|v\[\d+:\d+\]), (v\d+|v\[\d+:\d+\]|\[[^\]]*\]), s\[(\d+):\d+\] dmask:(\w+) dim:SQ_RSRC_IMG_2D unorm', rest); reg = lambda t: [int(t[1:])] if t[1] != '[' else list(range(*[int(q) + i for i, q in enumerate(t[2:-1].split(':'))]))
            c = reg(m[2]) if m[2][0] == 'v' else [int(q.strip()[1:]) for q in m[2][1:-1].split(',')]; x, y = s32(s.v[c[0]]), s32(s.v[c[1]]); w = [j for j in range(3) if [s.s[int(m[3]) + i] for i in range(8)] == s.table[j * 8:j * 8 + 8]]; assert w, 'no picture'
            p = s.pics[w[0]]; h, wd = p.shape[:2]; ok = (x >= 0) & (x < wd) & (y >= 0) & (y < h); s.wrong += int((~ok & e).sum()); s.count['texels'] = s.count.get('texels', 0) + int(e.sum()); d = reg(m[1])
            if op == 'image_load':
                q = p[np.clip(y, 0, h - 1), np.clip(x, 0, wd - 1)]; ch = [j for j in range(4) if int(m[4], 16) >> j & 1]
                for i, j in enumerate(ch): s.put('v%d' % d[i], bits(q[:, j]), e)
            else: assert op == 'image_store' and m[4] == '0xf'; k = e & ok; p[y[k], x[k]] = np.floor(np.clip(np.stack([fl(s.v[j]) for j in d[:3]], 1)[k], 0, 1) * F(s.steps) + F(.5)) / F(s.steps)
        elif op.startswith('global'):
            saddr = 's[' in rest; m = re.findall(r'v\[(\d+):\d+\]|s\[(\d+):\d+\]|\bv(\d+)|null', rest.split(' offset')[0]); st = 'store' in op; g = [int(next(q for q in t if q)) for t in m if any(t)]
            if saddr: ad = (g[0] if st else g[1]); base = np.full(64, s.s[g[2]] | s.s[g[2] + 1] << 32, Q) + s.v[ad]; data = g[1] if st else g[0]
            else: ad = g[0] if st else g[1]; data = g[1] if st else g[0]; base = s.v[ad].astype(Q) | s.v[ad + 1].astype(Q) << Q(32)
            i = (base + np.array(off, np.int64).astype(Q)).astype(np.int64) - MEM; n = {'dword': 1, 'dwordx2': 2, 'dwordx3': 3, 'dwordx4': 4}[op.split('_')[2]]; i >>= 2; bad = e & ((i < 0) | (i + n > len(s.mem))); s.wrong += int(bad.sum()); s.count['words'] = s.count.get('words', 0) + n * int(e.sum())
            for k in range(n):
                if st: j = e & ~bad; s.mem[i[j] + k] = s.v[data + k][j]
                else: s.put('v%d' % (data + k), s.mem[np.clip(i + k, 0, len(s.mem) - 1)], e)
        else: raise Exception('unknown: %s %s' % (op, rest))
    def scalar(s, b, a, target, rest):
        if b in ('s_waitcnt', 's_clause', 's_nop', 's_inst_prefetch', 's_code_end', 's_waitcnt_depctr'): return
        if b == 's_branch': return target
        if b.startswith('s_cbranch'): return target if {'scc0': not s.scc, 'scc1': s.scc, 'vccz': not s.vcc, 'vccnz': s.vcc, 'execz': not s.exec, 'execnz': s.exec}[b[10:]] else None
        if b.startswith('s_load'):
            n = int(b[13:] or 1) if 'dwordx' in b else 1; k = int(a[0].strip('s[').split(':')[0]) if a[0] != 'vcc' else 106; at = (s.pair(a[1]) + (s.lone(a[2]) if a[2] != 'null' else 0) - TAB) // 4; t = s.table
            if at >= (MEM - TAB) // 4: at -= (MEM - TAB) // 4; t = [int(v) for v in s.mem[at:at + n]]; at = 0
            assert 0 <= at and at + n <= len(t), at
            if a[0] == 'vcc': s.vcc = t[at] | t[at + 1] << 32
            else: s.s[k:k + n] = t[at:at + n]
            return
        L = s.lone
        if b.startswith('s_cmp'):
            _, _, how, ty = b.split('_'); x, y = (s.pair(o) if '64' in ty else L(o) for o in a)
            if ty[0] == 'i': x, y = sg(x), sg(y)
            s.scc = int(CMP[how](x, y)); return
        if b.startswith('s_cmpk'): raise Exception(b)
        if b.endswith('saveexec_b64'): old = s.exec; x = s.pair(a[1]); s.exec = {'s_and': x & old, 's_or': x | old, 's_andn2': x & ~old}[b[:-13]] & M64; s.to(a[0], old); s.scc = int(s.exec != 0); return
        if b.startswith('s_bitcmp'): s.scc = int((L(a[0]) >> (L(a[1]) & 31) & 1) == int(b[8])); return
        if b.endswith('_b64') and b != 's_lshl_b64':
            x = [s.pair(o) for o in a[1:]]
            if b == 's_cselect_b64': s.to(a[0], x[0] if s.scc else x[1]); return
            r = {'s_mov': lambda: x[0], 's_not': lambda: ~x[0], 's_and': lambda: x[0] & x[1], 's_or': lambda: x[0] | x[1], 's_xor': lambda: x[0] ^ x[1], 's_andn2': lambda: x[0] & ~x[1], 's_orn2': lambda: x[0] | ~x[1]}[b[:-4]]() & M64; s.to(a[0], r)
            if b != 's_mov_b64': s.scc = int(r != 0)
            return
        if b == 's_lshl_b64': r = s.pair(a[1]) << (L(a[2]) & 63) & M64; s.to(a[0], r); s.scc = int(r != 0); return
        if b in ('s_movk_i32', 's_addk_i32', 's_mulk_i32'): k = sg(int(a[1], 0) & 0xffff, 16); r = k if 'mov' in b else sg(L(a[0])) + k if 'add' in b else sg(L(a[0])) * k; s.to(a[0], r); return
        x = [L(o) for o in a[1:]]; r = None
        if b == 's_mov_b32': s.to(a[0], x[0]); return
        if b == 's_cselect_b32': s.to(a[0], x[0] if s.scc else x[1]); return
        if b in ('s_mul_i32', 's_mul_hi_u32', 's_sext_i32_i16', 's_sext_i32_i8'): s.to(a[0], x[0] * x[1] if b == 's_mul_i32' else x[0] * x[1] >> 32 if 'hi' in b else sg(x[0] & 0xffff, 16) if '16' in b else sg(x[0] & 255, 8)); return
        if b == 's_abs_i32': r = abs(sg(x[0])); s.to(a[0], r); s.scc = int(r != 0); return
        if b in ('s_add_i32', 's_sub_i32'): r = sg(x[0]) + sg(x[1]) * (1 if 'add' in b else -1); s.to(a[0], r); s.scc = int(not -2**31 <= r < 2**31); return
        if b in ('s_add_u32', 's_addc_u32'): r = x[0] + x[1] + (s.scc if 'addc' in b else 0); s.to(a[0], r); s.scc = r >> 32; return
        if b in ('s_sub_u32', 's_subb_u32'): r = x[0] - x[1] - (s.scc if 'subb' in b else 0); s.to(a[0], r); s.scc = int(r < 0); return
        if b[2:5] in ('min', 'max'): f = min if b[2:5] == 'min' else max; y = [sg(q) for q in x] if b.endswith('i32') else x; r = f(y); s.to(a[0], r); s.scc = int(r == y[0]); return
        k = x[1] & 31 if len(x) > 1 else 0
        if b.startswith('s_bfe'): o, w = x[1] & 31, x[1] >> 16 & 127; r = x[0] >> o & (1 << w) - 1; r = sg(r, w) if b == 's_bfe_i32' and w else r
        elif b == 's_bfm_b32': s.to(a[0], (1 << (x[0] & 31)) - 1 << (x[1] & 31)); return
        elif b in ('s_lshl1_add_u32', 's_lshl2_add_u32', 's_lshl3_add_u32', 's_lshl4_add_u32'): r = (x[0] << int(b[6])) + x[1]; s.to(a[0], r); s.scc = int(r > M32); return
        else: r = {'s_and_b32': lambda: x[0] & x[1], 's_or_b32': lambda: x[0] | x[1], 's_xor_b32': lambda: x[0] ^ x[1], 's_andn2_b32': lambda: x[0] & ~x[1], 's_not_b32': lambda: ~x[0], 's_lshl_b32': lambda: x[0] << k, 's_lshr_b32': lambda: x[0] >> k, 's_ashr_i32': lambda: sg(x[0]) >> k}[b]()
        s.to(a[0], r); s.scc = int(r & M32 != 0)

PROG = ['shrink', 'search', 'agree', 'cut', 'between', 'exact', 'quad']
def library():
    t = tempfile.mkdtemp(); subprocess.check_call(['gcc', '-O3', '-march=native', '-fopenmp', '-shared', '-fPIC', '-w', '-DPROGS=' + ','.join('main_' + n for n in PROG), '-o', t + '/l.so', here + '/fg5_lib.c', '-lm']); return ctypes.CDLL(t + '/l.so')
class Host:
    def __init__(s, a, b, half, steps=1023, lib=None, zero=0):
        s.l = lib or library(); s.a, s.b, s.o = a, b, np.zeros_like(a); s.h, s.w = a.shape[:2]; s.half, s.steps, s.zero = half, steps, zero; s.cw, s.ch = ((s.w >> half) + 7) // 8, ((s.h >> half) + 7) // 8; s.mem = np.zeros(4 * s.cw * s.ch + 16, U); s.n = s.cw * s.ch
    def groups(s, k): return (1, 1) if PROG[k] == 'cut' else ((s.w + 7) // 8, (s.h + 7) // 8) if PROG[k] == 'between' else ((s.w + 15) // 16, (s.h + 15) // 16) if PROG[k] == 'quad' else ((s.cw + 7) // 8, (s.ch + 7) // 8)
    def run(s, k, arg, box=None):
        gx, gy = s.groups(k); x0, y0, x1, y1 = box or (0, 0, gx, gy); P = lambda x: x.ctypes.data_as(ctypes.c_void_p); s.l.run(k, P(s.a), P(s.b), P(s.o), P(s.mem), s.w, s.h, s.cw, s.ch, s.half, s.zero, s.steps, arg, x0, y0, x1, y1)
LEVEL = [[('shrink', 0), ('search', 0), ('agree', 3), ('agree', 1 | 1 << 8), ('agree', 1), ('cut', 1 << 8), ('between', 1 << 8)],
  [('shrink', 0), ('search', 0), ('agree', 3), ('agree', 1 | 1 << 8), ('cut', 0), ('exact', 0), ('quad', 1 | 1 << 8)], [('shrink', 0), ('search', 0), ('agree', 3), ('agree', 1 | 1 << 8), ('cut', 0), ('exact', 0), ('quad', 1 << 8)]]          # as blob5.c has them
def half5(level, w): return (2 if w > 2560 and level > 1 else int(w > 1280)) if level else int(w > 2560)

# ---- scenes: old, new and what is truly in the middle ----
def grain(x, y): n = x.astype(np.int64).astype(U) * U(374761393) + y.astype(np.int64).astype(U) * U(668265263); n = (n ^ n >> U(13)) * U(1274126177); return ((n ^ n >> U(16)) & U(65535)).astype(F) / 65535
def soft(x, y):
    i, j = np.floor(x), np.floor(y); a, b = x - i, y - j; a = a * a * (3 - 2 * a); b = b * b * (3 - 2 * b); return (grain(i, j) * (1 - a) + grain(i + 1, j) * a) * (1 - b) + (grain(i, j + 1) * (1 - a) + grain(i + 1, j + 1) * a) * b
def scene(name, t, w, h):
    y, x = np.mgrid[0:h, 0:w].astype(F); z = w / 1280; x /= z; y /= z; W, H = w / z, h / z; vx, vy = {'still': (0, 0), 'pan': (24, 6), 'fast': (72, 14), 'zoom': (0, 0), 'object': (0, 0), 'follow': (22, 0), 'cut': (0, 0), 'slow': (5, -2)}[name]; u, v = x - vx * t, y - vy * t
    if name == 'zoom': k = 1 - .045 * t; u, v = (x - W / 2) * k, (y - H / 2) * k
    if name == 'cut' and t > .75: u, v = u + 5000, v + 900
    def tex(u, v, q): u = u + q * 311; return .35 * soft(u / 61, v / 61) + .25 * soft(u / 19, v / 19) + .2 * soft(u / 7, v / 7) + .2 * soft(u / 2.4, v / 2.4)
    c = np.stack([tex(u, v, 0), tex(u, v, 2), tex(u, v, 5)], 2); q = u - 170 * np.floor(u / 170); c[(q > 60) & (q < 66)] = (.1, .09, .08)            # poles
    if name == 'cut' and t > .75: c *= .5
    if name in ('object', 'follow'):                      # somebody: walks by, or the camera follows him
        ox, oy = (420 + 34 * t, 330 - 9 * t) if name == 'object' else (W / 2 + 2 * t, 380.); m = ((x - ox) / 52) ** 2 + ((y - oy) / 120) ** 2 < 1; k = tex(x - ox + 900, y - oy, 9); c[m] = np.stack([k, .3 * k, 1 - k], 2)[m]
    # on top, standing still: letters, a thin frame, a round map with a line around it, a bar
    a = (y > H - 64) & (y < H - 40) & (x > 40) & (x < 300) & (grain(x // 3, y // 3 + 77) > .5) & (x % 18 < 13); c[a] = 1; r = np.hypot(x - W + 130, y - H + 120); c[np.abs(r - 80) < 1.6] = .9; c[r < 78] = c[r < 78] * .35 + .1
    a = (x > 40) & (x < 260) & (y > 40) & (y < 52); c[a] = (.6, .12, .1); a = (((np.abs(x - 40) < 1) | (np.abs(x - 260) < 1)) & (y > 34) & (y < 58)) | (((np.abs(y - 34) < 1) | (np.abs(y - 58) < 1)) & (x > 40) & (x < 260)); c[a] = .85
    return np.ascontiguousarray((np.floor(np.clip(c, 0, 1) * 1023 + .5) / 1023).astype(F))
def hud(w, h): y, x = np.mgrid[0:h, 0:w] / (w / 1280); W, H = 1280, h / (w / 1280); return ((x > 34) & (x < 306) & (((y > H - 70) & (y < H - 34)) | ((y > 28) & (y < 64)))) | (np.hypot(x - W + 130, y - H + 120) < 84)

def compare(steps, w, h, half, name, groups, zero=0, seed=1):
    """how many words or pixels are not what the processor makes of them"""
    d, code = header(); at = disassemble(code); r = np.random.default_rng(seed); q = Host(scene(name, 0, w, h), scene(name, 1, w, h), half, zero=zero); table = [int(v) for v in r.integers(1, 2**31, 24)] + [MEM & M32, MEM >> 32, w, h, q.cw, q.ch, half, zero]; out = {}
    for k, arg in steps:
        i = PROG.index(k); gx, gy = q.groups(i); before = q.mem.copy(); q.o[:] = -1; q.run(i, arg); want, wo = q.mem, q.o; pick = [(0, 0), (gx - 1, gy - 1)] + [(int(r.integers(gx)), int(r.integers(gy))) for _ in range(groups)] if gx * gy > 1 else [(0, 0)]; cnt = {}; bad = tot = wrong = 0
        for x, y in dict.fromkeys(pick):
            o = np.full_like(q.o, -1); c = Chip(at, table, [q.a, q.b, o], before.copy(), 1023); c.group(d['FG5_' + k.upper()], arg, x, y); wrong += c.wrong
            for a in c.count: cnt[a] = cnt.get(a, 0) + c.count[a] / len(set(pick))
            if k in ('between', 'quad'): m = o[..., 0] >= 0; ref = np.zeros(m.shape, bool); z = 16 if k == 'quad' else 8; ref[y * z:y * z + z, x * z:x * z + z] = True; bad += int((m != ref).sum()) + int((np.abs(o - wo)[m].max(1) > 1.5 / 1023).sum()); tot += int(m.sum())
            else: ch = c.mem != before; bad += int((np.abs(fl(c.mem[ch].copy()) - fl(want[ch].copy())) > 1e-5).sum()) if k == 'shrink' else int((c.mem[ch] != want[ch]).sum()); tot += int(ch.sum())
        out.setdefault(k, []).append((bad, tot, wrong, cnt, gx * gy))
    return out

# ---- how good ----
def db(a, b): e = float(np.mean((a - b) ** 2)); return 10 * np.log10(1 / e) if e else 99.
def box(a, n=8): s = np.cumsum(np.cumsum(np.pad(a.astype(np.float64), ((1, 0), (1, 0))), 0), 1); return (s[n:, n:] - s[:-n, n:] - s[n:, :-n] + s[:-n, :-n]) / (n * n)
def ssim(a, b): a, b = (x @ np.array([.299, .587, .114], F) for x in (a, b)); m, n = box(a), box(b); return float(np.mean((2 * m * n + 1e-4) * (2 * (box(a * b) - m * n) + 9e-4) / ((m * m + n * n + 1e-4) * (box(a * a) - m * m + box(b * b) - n * n + 9e-4))))
def odd(o, a, b, t): lo = np.minimum(np.minimum(a, b), t); hi = np.maximum(np.maximum(a, b), t); return 100 * float((np.maximum(lo - o, o - hi).max(2) > .08).mean())        # neither of the two pictures nor the truth: this is what flickers
def quality(sizes, names, levels=(0, 1, 2)):
    lib = library(); all_ = []
    for w, h in sizes:
        m = hud(w, h)
        for n in names:
            a, t, b = (scene(n, q, w, h) for q in (0, .5, 1)); row = [w, h, n, db((a + b) / 2, t)]
            for l in levels:
                q = Host(a, b, half5(l, w), lib=lib)
                for k, arg in LEVEL[l]: q.run(PROG.index(k), arg)
                row += [db(q.o, t), ssim(q.o, t), db(q.o[m], t[m]), odd(q.o, a, b, t), int(q.mem[4 * q.n]), bool((q.o == b).all())]
            all_.append(row); print('%4d x %4d %-7s mix %4.1f |' % tuple(row[:4]), ' | '.join('%4.1f %.3f on top %4.1f odd %.2f%s' % (*row[4 + i * 6:8 + i * 6], ' cut' if row[8 + i * 6] else '') for i in range(len(levels))), flush=True)
    return all_

# ---- what a picture costs ----
CU, HZ, TEX, BYTES = 36, 2.23e9, 4, 448e9                 # compute units, clock, pixels each reads or writes a turn, memory a second
def cost(l, w, h, name, groups=6):
    """in ms if nothing ever waits: instructions (one a turn in each unit), pixels read and written, and the three pictures once through memory"""
    r = compare(LEVEL[l], w, h, half5(l, w), name, groups); v = t = 0; bad = 0
    for k in r:
        for b, _, wrong, c, n in r[k]: bad += b + wrong; v += c.get('v', 0) * n; t += c.get('image', 0) * 64 * n + c.get('global', 0) * 64 * n
    return v / (CU * HZ) * 1e3, t / (CU * TEX * HZ) * 1e3, 3 * 4 * w * h / BYTES * 1e3, bad
if __name__ == '__main__':
    if sys.argv[1:] == ['cost']:
        for w, h in ((2560, 1440), (3200, 1800), (3840, 2160)):
            for l in range(3): v, t, m, bad = cost(l, w, h, 'pan', 40); print('%d x %d level %d: %.2f ms of instructions, %.2f of pixels, %.2f of memory; at best %.2f, one after the other %.2f' % (w, h, l, v, t, m, max(v, t, m), v + t + m), 'NOT THE SAME' if bad else '', flush=True)
    else:
        bad = 0
        for l, w, h, n in ((0, 652, 364, 'pan'), (0, 2570, 404, 'follow'), (1, 652, 364, 'pan'), (1, 1300, 364, 'object'), (1, 1300, 364, 'zoom'), (2, 1300, 364, 'pan'), (2, 2570, 404, 'follow'), (2, 652, 364, 'cut'), (0, 652, 364, 'cut')):
            for k, rs in compare(LEVEL[l], w, h, half5(l, w), n, 5).items(): b = sum(r[0] + r[2] for r in rs); bad += b; print('FAIL ' if b else 'ok   ', 'level %d, %d x %d, %s: %s, %d of %d not the same' % (l, w, h, n, k, b, sum(r[1] for r in rs)), flush=True)
        sys.exit(bool(bad))
