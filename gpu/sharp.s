	.text
	.amdgcn_target "amdgcn--amdpal--gfx704"
	.globl	copy                            ; -- Begin function copy
	.p2align	8
	.type	copy,@function
copy:                                   ; @copy
; %bb.0:
	s_lshl_b32 s16, s16, 3
	s_lshl_b32 s17, s17, 3
	v_add_i32_e32 v4, vcc, s16, v0
	v_add_i32_e32 v5, vcc, s17, v1
	image_load v[0:3], v[4:5], s[0:7] dmask:0xf unorm
	s_waitcnt vmcnt(0)
	image_store v[0:3], v[4:5], s[8:15] dmask:0xf unorm
	s_endpgm
.Lfunc_end0:
	.size	copy, .Lfunc_end0-copy
                                        ; -- End function
	.section	.AMDGPU.csdata,"",@progbits
; Kernel info:
; codeLenInByte = 40
; NumSgprs: 20
; NumVgprs: 6
; ScratchSize: 0
; MemoryBound: 0
; FloatMode: 240
; IeeeMode: 0
; LDSByteSize: 0 bytes/workgroup (compile time only)
; SGPRBlocks: 2
; VGPRBlocks: 1
; NumSGPRsForWavesPerEU: 20
; NumVGPRsForWavesPerEU: 6
; Occupancy: 8
; WaveLimiterHint : 0
; COMPUTE_PGM_RSRC2:SCRATCH_EN: 0
; COMPUTE_PGM_RSRC2:USER_SGPR: 0
; COMPUTE_PGM_RSRC2:TRAP_HANDLER: 0
; COMPUTE_PGM_RSRC2:TGID_X_EN: 0
; COMPUTE_PGM_RSRC2:TGID_Y_EN: 0
; COMPUTE_PGM_RSRC2:TGID_Z_EN: 0
; COMPUTE_PGM_RSRC2:TIDIG_COMP_CNT: 0
	.text
	.globl	sharp                           ; -- Begin function sharp
	.p2align	8
	.type	sharp,@function
sharp:                                  ; @sharp
; %bb.0:
	s_mov_b32 s18, s15
	s_lshl_b32 s15, s16, 3
	s_lshl_b32 s16, s17, 3
	v_add_i32_e32 v4, vcc, s15, v0
	v_add_i32_e32 v5, vcc, s16, v1
	s_and_b32 s15, s2, 0x3fff
	s_bfe_u32 s16, s2, 0xe000e
	v_add_i32_e32 v1, vcc, 1, v4
	v_add_i32_e32 v2, vcc, 1, v5
	v_min_i32_e32 v1, s15, v1
	v_min_i32_e32 v10, s16, v2
	v_mov_b32_e32 v2, v5
	v_mov_b32_e32 v9, v4
	v_add_i32_e32 v0, vcc, -1, v4
	image_load v[6:8], v[1:2], s[0:7] dmask:0x7 unorm
	image_load v[9:11], v[9:10], s[0:7] dmask:0x7 unorm
	v_add_i32_e32 v1, vcc, -1, v5
	v_max_i32_e32 v0, 0, v0
	v_max_i32_e32 v3, 0, v1
	v_mov_b32_e32 v2, v4
	v_mov_b32_e32 v1, v5
	image_load v[12:14], v[2:3], s[0:7] dmask:0x7 unorm
	image_load v[15:17], v[0:1], s[0:7] dmask:0x7 unorm
	image_load v[0:3], v[4:5], s[0:7] dmask:0xf unorm
	s_mov_b32 s15, 0
	s_waitcnt vmcnt(3)
	v_min_f32_e32 v18, v8, v11
	v_max_f32_e32 v21, v6, v9
	v_max_f32_e32 v22, v7, v10
	v_max_f32_e32 v23, v8, v11
	v_min_f32_e32 v19, v7, v10
	v_min_f32_e32 v20, v6, v9
	s_waitcnt vmcnt(1)
	v_add_f32_e32 v24, v14, v17
	v_min3_f32 v18, v14, v17, v18
	v_max3_f32 v14, v14, v17, v23
	v_max3_f32 v17, v13, v16, v22
	v_max3_f32 v21, v12, v15, v21
	v_max_f32_e32 v22, 0x3a83126f, v21
	v_max_f32_e32 v23, 0x3a83126f, v17
	v_max_f32_e32 v25, 0x3a83126f, v14
	v_mul_f32_e32 v25, -4.0, v25
	v_mul_f32_e32 v23, -4.0, v23
	v_mul_f32_e32 v22, -4.0, v22
	v_rcp_f32_e32 v25, v25
	v_rcp_f32_e32 v23, v23
	v_rcp_f32_e32 v22, v22
	v_min3_f32 v20, v12, v15, v20
	v_min3_f32 v19, v13, v16, v19
	v_mul_f32_e32 v25, v18, v25
	v_min_f32_e32 v18, 0x3f7fbe77, v18
	v_mul_f32_e32 v23, v19, v23
	v_min_f32_e32 v19, 0x3f7fbe77, v19
	v_mul_f32_e32 v22, v20, v22
	v_min_f32_e32 v20, 0x3f7fbe77, v20
	v_mul_f32_e32 v20, 4.0, v20
	v_mul_f32_e32 v19, 4.0, v19
	v_mul_f32_e32 v18, 4.0, v18
	v_add_f32_e32 v18, -4.0, v18
	v_add_f32_e32 v19, -4.0, v19
	v_add_f32_e32 v20, -4.0, v20
	v_rcp_f32_e32 v20, v20
	v_rcp_f32_e32 v19, v19
	v_rcp_f32_e32 v18, v18
	v_sub_f32_e32 v14, 1.0, v14
	v_sub_f32_e32 v17, 1.0, v17
	v_sub_f32_e32 v21, 1.0, v21
	v_mul_f32_e32 v20, v21, v20
	v_mul_f32_e32 v17, v17, v19
	v_mul_f32_e32 v14, v14, v18
	v_max_f32_e32 v18, v22, v20
	v_max_f32_e32 v17, v23, v17
	v_max_f32_e32 v14, v25, v14
	v_max3_f32 v14, v18, v17, v14
	v_min_f32_e32 v14, 0, v14
	v_max_f32_e32 v14, 0xbe400000, v14
	v_mul_f32_e32 v14, s18, v14
	v_add_f32_e32 v6, v6, v9
	v_mul_f32_e32 v9, 4.0, v14
	v_add_f32_e32 v9, 1.0, v9
	v_add_f32_e32 v13, v13, v16
	v_add_f32_e32 v12, v12, v15
	v_add_f32_e32 v8, v8, v11
	v_add_f32_e32 v7, v7, v10
	v_rcp_f32_e32 v9, v9
	v_add_f32_e32 v6, v12, v6
	v_add_f32_e32 v7, v13, v7
	v_add_f32_e32 v8, v24, v8
	v_mul_f32_e32 v8, v8, v14
	v_mul_f32_e32 v7, v7, v14
	v_mul_f32_e32 v6, v6, v14
	s_waitcnt vmcnt(0)
	v_add_f32_e32 v0, v6, v0
	v_add_f32_e32 v1, v7, v1
	v_add_f32_e32 v2, v8, v2
	v_mul_f32_e32 v2, v2, v9
	v_mul_f32_e32 v1, v1, v9
	v_mul_f32_e32 v0, v0, v9
	image_store v[0:3], v[4:5], s[8:15] dmask:0xf unorm
	s_endpgm
.Lfunc_end1:
	.size	sharp, .Lfunc_end1-sharp
                                        ; -- End function
	.section	.AMDGPU.csdata,"",@progbits
; Kernel info:
; codeLenInByte = 488
; NumSgprs: 21
; NumVgprs: 26
; ScratchSize: 0
; MemoryBound: 0
; FloatMode: 240
; IeeeMode: 0
; LDSByteSize: 0 bytes/workgroup (compile time only)
; SGPRBlocks: 2
; VGPRBlocks: 6
; NumSGPRsForWavesPerEU: 21
; NumVGPRsForWavesPerEU: 26
; Occupancy: 8
; WaveLimiterHint : 0
; COMPUTE_PGM_RSRC2:SCRATCH_EN: 0
; COMPUTE_PGM_RSRC2:USER_SGPR: 0
; COMPUTE_PGM_RSRC2:TRAP_HANDLER: 0
; COMPUTE_PGM_RSRC2:TGID_X_EN: 0
; COMPUTE_PGM_RSRC2:TGID_Y_EN: 0
; COMPUTE_PGM_RSRC2:TGID_Z_EN: 0
; COMPUTE_PGM_RSRC2:TIDIG_COMP_CNT: 0
	.section	".note.GNU-stack","",@progbits
	.amd_amdgpu_isa "amdgcn--amdpal--gfx704"
	.amdgpu_pal_metadata
---
amdpal.pipelines:
  - .hardware_stages:
      .cs:
        .entry_point:    sharp
        .scratch_memory_size: 0
        .sgpr_count:     0x15
        .vgpr_count:     0x1a
    .registers:
      0x2e12 (COMPUTE_PGM_RSRC1): 0x2f0087
      0x2e13 (COMPUTE_PGM_RSRC2): 0
...
	.end_amdgpu_pal_metadata
