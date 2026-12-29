; SPDX-License-Identifier: GPL-3.0-or-later
; Two small programs for the graphics chip of the PS4 (GCN, gfx7).
; copy:  dst[p] = src[p]
; sharp: robust contrast adaptive sharpening, the method of AMD's FSR 1 (MIT)
;        written anew. Five pixels in a cross. A pixel is pushed away from its
;        neighbours as far as it can go without leaving black..white anywhere,
;        so halos stay small. Works in the space the picture is shown in.
target triple = "amdgcn--amdpal"
declare <4 x float> @llvm.amdgcn.image.load.2d.v4f32.i32(i32, i32, i32, <8 x i32>, i32, i32)
declare void @llvm.amdgcn.image.store.2d.v4f32.i32(<4 x float>, i32, i32, i32, <8 x i32>, i32, i32)
declare <3 x float> @llvm.minnum.v3f32(<3 x float>, <3 x float>)
declare <3 x float> @llvm.maxnum.v3f32(<3 x float>, <3 x float>)
declare float @llvm.maxnum.f32(float, float)
declare float @llvm.minnum.f32(float, float)
declare float @llvm.amdgcn.rcp.f32(float)
declare i32 @llvm.smax.i32(i32, i32)
declare i32 @llvm.smin.i32(i32, i32)

define amdgpu_cs void @copy(<8 x i32> inreg %src, <8 x i32> inreg %dst, i32 inreg %gx, i32 inreg %gy, i32 %tx, i32 %ty) {
  %ox = shl i32 %gx, 3
  %oy = shl i32 %gy, 3
  %x = add i32 %ox, %tx
  %y = add i32 %oy, %ty
  %c = call <4 x float> @llvm.amdgcn.image.load.2d.v4f32.i32(i32 15, i32 %x, i32 %y, <8 x i32> %src, i32 0, i32 0)
  call void @llvm.amdgcn.image.store.2d.v4f32.i32(<4 x float> %c, i32 15, i32 %x, i32 %y, <8 x i32> %dst, i32 0, i32 0)
  ret void
}

define amdgpu_cs void @sharp(<8 x i32> inreg %src, <8 x i32> inreg %dst, i32 inreg %gx, i32 inreg %gy, i32 %tx, i32 %ty) {
  %ox = shl i32 %gx, 3
  %oy = shl i32 %gy, 3
  %x = add i32 %ox, %tx
  %y = add i32 %oy, %ty
  ; the size stands in the descriptor: width-1 and height-1
  %d2 = extractelement <8 x i32> %src, i32 2
  %w1 = and i32 %d2, 16383
  %hs = lshr i32 %d2, 14
  %h1 = and i32 %hs, 16383
  %xm = sub i32 %x, 1
  %xl = call i32 @llvm.smax.i32(i32 %xm, i32 0)
  %xp = add i32 %x, 1
  %xr = call i32 @llvm.smin.i32(i32 %xp, i32 %w1)
  %ym = sub i32 %y, 1
  %yu = call i32 @llvm.smax.i32(i32 %ym, i32 0)
  %yp = add i32 %y, 1
  %yd = call i32 @llvm.smin.i32(i32 %yp, i32 %h1)
  %e4 = call <4 x float> @llvm.amdgcn.image.load.2d.v4f32.i32(i32 15, i32 %x, i32 %y, <8 x i32> %src, i32 0, i32 0)
  %b4 = call <4 x float> @llvm.amdgcn.image.load.2d.v4f32.i32(i32 15, i32 %x, i32 %yu, <8 x i32> %src, i32 0, i32 0)
  %d4 = call <4 x float> @llvm.amdgcn.image.load.2d.v4f32.i32(i32 15, i32 %xl, i32 %y, <8 x i32> %src, i32 0, i32 0)
  %f4 = call <4 x float> @llvm.amdgcn.image.load.2d.v4f32.i32(i32 15, i32 %xr, i32 %y, <8 x i32> %src, i32 0, i32 0)
  %h4 = call <4 x float> @llvm.amdgcn.image.load.2d.v4f32.i32(i32 15, i32 %x, i32 %yd, <8 x i32> %src, i32 0, i32 0)
  %e = shufflevector <4 x float> %e4, <4 x float> undef, <3 x i32> <i32 0, i32 1, i32 2>
  %b = shufflevector <4 x float> %b4, <4 x float> undef, <3 x i32> <i32 0, i32 1, i32 2>
  %d = shufflevector <4 x float> %d4, <4 x float> undef, <3 x i32> <i32 0, i32 1, i32 2>
  %f = shufflevector <4 x float> %f4, <4 x float> undef, <3 x i32> <i32 0, i32 1, i32 2>
  %h = shufflevector <4 x float> %h4, <4 x float> undef, <3 x i32> <i32 0, i32 1, i32 2>
  %n1 = call <3 x float> @llvm.minnum.v3f32(<3 x float> %b, <3 x float> %d)
  %n2 = call <3 x float> @llvm.minnum.v3f32(<3 x float> %f, <3 x float> %h)
  %mn = call <3 x float> @llvm.minnum.v3f32(<3 x float> %n1, <3 x float> %n2)
  %m1 = call <3 x float> @llvm.maxnum.v3f32(<3 x float> %b, <3 x float> %d)
  %m2 = call <3 x float> @llvm.maxnum.v3f32(<3 x float> %f, <3 x float> %h)
  %mx = call <3 x float> @llvm.maxnum.v3f32(<3 x float> %m1, <3 x float> %m2)
  ; how far down: min / (4 max). how far up: (1 - max) / (4 min - 4)
  %mxs = call <3 x float> @llvm.maxnum.v3f32(<3 x float> %mx, <3 x float> <float 0x3F50624DE0000000, float 0x3F50624DE0000000, float 0x3F50624DE0000000>)
  %mns = call <3 x float> @llvm.minnum.v3f32(<3 x float> %mn, <3 x float> <float 0x3FEFF7CEE0000000, float 0x3FEFF7CEE0000000, float 0x3FEFF7CEE0000000>)
  %mx4 = fmul <3 x float> %mxs, <float 4.0, float 4.0, float 4.0>
  %mn4 = fmul <3 x float> %mns, <float 4.0, float 4.0, float 4.0>
  %mn44 = fadd <3 x float> %mn4, <float -4.0, float -4.0, float -4.0>
  %one = fsub <3 x float> <float 1.0, float 1.0, float 1.0>, %mx
  %mx40 = extractelement <3 x float> %mx4, i32 0
  %mx41 = extractelement <3 x float> %mx4, i32 1
  %mx42 = extractelement <3 x float> %mx4, i32 2
  %mn40 = extractelement <3 x float> %mn44, i32 0
  %mn41 = extractelement <3 x float> %mn44, i32 1
  %mn42 = extractelement <3 x float> %mn44, i32 2
  %r0 = call float @llvm.amdgcn.rcp.f32(float %mx40)
  %r1 = call float @llvm.amdgcn.rcp.f32(float %mx41)
  %r2 = call float @llvm.amdgcn.rcp.f32(float %mx42)
  %q0 = call float @llvm.amdgcn.rcp.f32(float %mn40)
  %q1 = call float @llvm.amdgcn.rcp.f32(float %mn41)
  %q2 = call float @llvm.amdgcn.rcp.f32(float %mn42)
  %mn_0 = extractelement <3 x float> %mn, i32 0
  %mn_1 = extractelement <3 x float> %mn, i32 1
  %mn_2 = extractelement <3 x float> %mn, i32 2
  %on_0 = extractelement <3 x float> %one, i32 0
  %on_1 = extractelement <3 x float> %one, i32 1
  %on_2 = extractelement <3 x float> %one, i32 2
  %a0 = fmul float %mn_0, %r0
  %a1 = fmul float %mn_1, %r1
  %a2 = fmul float %mn_2, %r2
  %z0 = fneg float %a0
  %z1 = fneg float %a1
  %z2 = fneg float %a2
  %u0 = fmul float %on_0, %q0
  %u1 = fmul float %on_1, %q1
  %u2 = fmul float %on_2, %q2
  %l0 = call float @llvm.maxnum.f32(float %z0, float %u0)
  %l1 = call float @llvm.maxnum.f32(float %z1, float %u1)
  %l2 = call float @llvm.maxnum.f32(float %z2, float %u2)
  %l01 = call float @llvm.maxnum.f32(float %l0, float %l1)
  %l = call float @llvm.maxnum.f32(float %l01, float %l2)
  %lm = call float @llvm.minnum.f32(float %l, float 0.0)
  %lc = call float @llvm.maxnum.f32(float %lm, float -0.1875)
  ; how strong, 0..1: found in the finished code by this odd value and changed there
  %lobe = fmul float %lc, 0x3FEBD70A40000000
  %s1 = fadd <3 x float> %b, %d
  %s2 = fadd <3 x float> %f, %h
  %sum = fadd <3 x float> %s1, %s2
  %lv0 = insertelement <3 x float> undef, float %lobe, i32 0
  %lv = shufflevector <3 x float> %lv0, <3 x float> undef, <3 x i32> zeroinitializer
  %sl = fmul <3 x float> %sum, %lv
  %num = fadd <3 x float> %sl, %e
  %l4 = fmul float %lobe, 4.0
  %l41 = fadd float %l4, 1.0
  %rc = call float @llvm.amdgcn.rcp.f32(float %l41)
  %rv0 = insertelement <3 x float> undef, float %rc, i32 0
  %rv = shufflevector <3 x float> %rv0, <3 x float> undef, <3 x i32> zeroinitializer
  %o = fmul <3 x float> %num, %rv
  %o0 = extractelement <3 x float> %o, i32 0
  %o1 = extractelement <3 x float> %o, i32 1
  %o2 = extractelement <3 x float> %o, i32 2
  %ea = extractelement <4 x float> %e4, i32 3
  %t0 = insertelement <4 x float> undef, float %o0, i32 0
  %t1 = insertelement <4 x float> %t0, float %o1, i32 1
  %t2 = insertelement <4 x float> %t1, float %o2, i32 2
  %t3 = insertelement <4 x float> %t2, float %ea, i32 3
  call void @llvm.amdgcn.image.store.2d.v4f32.i32(<4 x float> %t3, i32 15, i32 %x, i32 %y, <8 x i32> %dst, i32 0, i32 0)
  ret void
}
