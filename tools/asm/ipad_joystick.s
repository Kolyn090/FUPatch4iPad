// Experimental iPad-only joystick: converter-owned geometry/compact shadows.
// Absolute constants; native sources and accepted layout helper remain intact.
.text
.p2align 2
geometry:
 stp x8, x9, [sp, #-0xb0]!
 stp x10, x11, [sp, #0x10]
 stp x12, x13, [sp, #0x20]
 stp x14, x15, [sp, #0x30]
 stp x16, x17, [sp, #0x40]
 stp q0, q1, [sp, #0x50]
 stp q2, q3, [sp, #0x70]
 str x30, [sp, #0x90]
 mrs x8, nzcv
 str x8, [sp, #0x98]
 mrs x8, fpsr
 str x8, [sp, #0xa0]
 bl match
 cmp w8, #0
 b.lt Jgeo_original
 bl eligible
 cbz w8, Jgeo_original
 sub sp, sp, #0x800
 mov x9, x21
 add x10, sp, #0x100
 mov w11, #112
Jgeo_copy:
 ldp x12, x13, [x9], #16
 stp x12, x13, [x10], #16
 subs w11, w11, #1
 b.ne Jgeo_copy
 add x9, sp, #0x50
 ldp q0, q1, [x20]
 ldp q2, q3, [x20, #0x20]
 stp q0, q1, [x9]
 stp q2, q3, [x9, #0x20]
 adr x9, target_table
 mov w11, #6
Jgeo_group:
 ldr w12, [x9]
 add x10, sp, #0x100
 add x10, x10, x12, lsl #7
 ldr x13, [x9, #16]
 str x13, [x10, #16]
 ldr x13, [x9, #24]
 str x13, [x10, #32]
 ldr x13, [x9, #32]
 str x13, [x10, #48]
 ldr x13, [x9, #40]
 str x13, [x10, #64]
 ldr x13, [x9, #48]
 str x13, [x10, #80]
 ldr x13, [x9, #56]
 str x13, [x10, #96]
 ldr w13, [x20, #0xc]
 cmp w12, w13
 b.ne Jgeo_next
 ldr x13, [x9, #4]
 str x13, [sp, #0x70]
 str xzr, [sp, #0x80]
Jgeo_next:
 add x9, x9, #64
 subs w11, w11, #1
 b.ne Jgeo_group
 add x8, sp, #0x800
 ldr x9, [x8, #0xa0]
 msr fpsr, x9
 ldr x9, [x8, #0x98]
 msr nzcv, x9
 ldr x30, [x8, #0x90]
 ldp q0, q1, [x8, #0x50]
 ldp q2, q3, [x8, #0x70]
 ldp x10, x11, [x8, #0x10]
 ldp x12, x13, [x8, #0x20]
 ldp x14, x15, [x8, #0x30]
 ldp x16, x17, [x8, #0x40]
 ldp x8, x9, [x8]
 add x20, sp, #0x50
 add x21, sp, #0x100
 ldrsw x8, [x20, #0xc]
 add x4, x21, x8, lsl #7
 ldrsw x8, [x4]
 BRA 0x1003A35D4
Jgeo_original:
 ldr x9, [sp, #0xa0]
 msr fpsr, x9
 ldr x9, [sp, #0x98]
 msr nzcv, x9
 ldr x30, [sp, #0x90]
 ldp q0, q1, [sp, #0x50]
 ldp q2, q3, [sp, #0x70]
 ldp x10, x11, [sp, #0x10]
 ldp x12, x13, [sp, #0x20]
 ldp x14, x15, [sp, #0x30]
 ldp x16, x17, [sp, #0x40]
 ldp x8, x9, [sp]
 add sp, sp, #0xb0
 BRA 0x10049E900

// Shared eligibility: scratch X8-17,Q0-3,flags; no writes/calls.
eligible:
 ADDR x9 0x100618000
 ldr x9, [x9, #0x1c8]
 cbz x9, Jeligible_no
 ldr x9, [x9]
 cbz x9, Jeligible_no
 ldr s0, [x9, #0x168]
 ldr s1, [x9, #0x16c]
 fcvtzu w10, s0
 ucvtf s2, w10
 fcmp s0, s2
 b.ne Jeligible_no
 cmp w10, #1899
 b.lo Jeligible_no
 cmp w10, #4096
 b.hi Jeligible_no
 fcvtzu w10, s1
 ucvtf s2, w10
 fcmp s1, s2
 b.ne Jeligible_no
 cmp w10, #1117
 b.lo Jeligible_no
 cmp w10, #4096
 b.hi Jeligible_no
 ADDR x9 0x100618000
 ldr x9, [x9, #0x158]
 cbz x9, Jeligible_no
 ldr x9, [x9]
 cbz x9, Jeligible_no
 ldr w10, [x9, #0x16d0]
 movz w11, #0xcccd
 movk w11, #0x3fcc, lsl #16
 cmp w10, w11
 b.ne Jeligible_no
 // The anchor snapshot must match the admitted current viewport.
 mov w11, #0x427c0000
 fmov s3, w11
 fsub s2, s1, s3
 fdiv s2, s2, s1
 fmul s2, s1, s2
 ADDR x9 0x106109340
 ldr s3, [x9, #4]
 fcmp s2, s3
 b.ne Jeligible_no
 ldr w10, [x9]
 mov w11, #0x430d0000
 cmp w10, w11
 b.ne Jeligible_no
 mov w8, #1
 ret
Jeligible_no:
 mov w8, #0
 ret

// Inputs X20 compact, X4 geometry, X21 table. Role W8=0..5/-1.
match:
 ldr w9, [x20, #0xc]
 sub w8, w9, #3
 cmp w8, #3
 b.ls Jmatch_role
 cmp w9, #12
 b.eq Jmatch_circle
 cmp w9, #13
 b.ne Jmatch_no
 mov w8, #5
 b Jmatch_role
Jmatch_circle:
 mov w8, #4
Jmatch_role:
 adr x10, identities
 add x10, x10, x8, lsl #3
 ldp w11, w12, [x10]
 ldr w13, [x20]
 cmp w11, w13
 b.ne Jmatch_no
 ldr w13, [x20, #4]
 cmp w12, w13
 b.ne Jmatch_no
 ldr w13, [x20, #8]
 cmp w12, w13
 b.ne Jmatch_no
 ldr w11, [x20, #0x10]
 cmp w8, #4
 b.lo Jmatch_arrowflags
 b.eq Jmatch_circleflags
 movz w12, #0x20
 movk w12, #0x8000, lsl #16
 b Jmatch_flags
Jmatch_circleflags:
 movz w12, #0x40
 movk w12, #0x8000, lsl #16
 b Jmatch_flags
Jmatch_arrowflags:
 bic w11, w11, #0x80
 mov w12, #0x80000001
Jmatch_flags:
 cmp w11, w12
 b.ne Jmatch_no
 adr x10, source_table
 add x10, x10, x8, lsl #6
 ldr x11, [x10, #4]
 ldr x12, [x20, #0x20]
 cmp x11, x12
 b.ne Jmatch_no
 ldr x11, [x20, #0x30]
 cbnz x11, Jmatch_no
 adr x10, source_table
 mov w17, #6
Jmatch_group:
 ldr w9, [x10]
 add x11, x21, x9, lsl #7
 ldr w12, [x10, #12]
 ldr w13, [x11]
 and w14, w12, #0xffff
 cmp w13, w14
 b.ne Jmatch_no
 lsr w12, w12, #16
 ldrb w13, [x11, #0x70]
 cmp w12, w13
 b.ne Jmatch_no
 add x12, x10, #16
 add x13, x11, #16
 mov w14, #6
Jmatch_fields:
 ldr x15, [x12], #8
 ldr x16, [x13]
 cmp x15, x16
 b.ne Jmatch_no
 add x13, x13, #16
 subs w14, w14, #1
 b.ne Jmatch_fields
 add x10, x10, #64
 subs w17, w17, #1
 b.ne Jmatch_group
 ret
Jmatch_no:
 mov w8, #-1
 ret

acquire:
 stp x8, x9, [sp, #-0xb0]!
 stp x10, x11, [sp, #0x10]
 stp x12, x13, [sp, #0x20]
 stp x14, x15, [sp, #0x30]
 stp x16, x17, [sp, #0x40]
 stp q0, q1, [sp, #0x50]
 stp q2, q3, [sp, #0x70]
 str x30, [sp, #0x90]
 mrs x8, nzcv
 str x8, [sp, #0x98]
 mrs x8, fpsr
 str x8, [sp, #0xa0]
 bl eligible
 cbz w8, Jacq_original
 ADDR x9 0x100618000
 ldr x9, [x9, #0x358]
 cbz x9, Jacq_original
 ldr x9, [x9]
 cbz x9, Jacq_original
 ldr w10, [x9, #0x12e0]
 cmp w10, #23
 b.hi Jacq_original
 cmp w10, #22
 b.eq Jacq_original
 ldr w12, [x9, #0x15a4]
 adr x11, refresh_layout_counts
 ldrb w11, [x11, x10]
 cmp w12, w11
 b.ne Jacq_original
 ADDR x11 0x100730ae8
 ldr x11, [x11, x10, lsl #3]
 cbz x11, Jacq_original
 str x11, [sp, #0xa8]
 mov w10, w12
 ldr x9, [x9, #0x12e8]
 cbz x9, Jacq_original
 mov x11, #0x70
 madd x14, x20, x11, x9
 ldr s0, [x1]
 ldr s1, [x1, #4]
 fcvtzu w15, s0
 fcvtzu w16, s1
 ucvtf s2, w15
 ucvtf s3, w16
 fcmp s0, s2
 b.ne Jacq_original
 fcmp s1, s3
 b.ne Jacq_original
 mov w17, #0
Jacq_loop:
 ldr x11, [sp, #0xa8]
 ldr w12, [x11, #4]
 ldr w13, [x11, #8]
 cmp w12, w13
 b.ne Jacq_next
 cmp w12, #532
 b.eq Jacq_arrow
 cmp w12, #537
 b.eq Jacq_disk
 cmp w12, #536
 b.ne Jacq_next
 cmp x9, x14
 b.ne Jacq_original
 ldr x11, [sp, #0xa8]
 ldr w12, [x11]
 cbnz w12, Jacq_original
 ldrh w12, [x9, #0x30]
 cmp w12, #192
 b.ne Jacq_original
 ldrh w12, [x9, #0x32]
 cmp w12, #192
 b.ne Jacq_original
 mov w8, #32
 b Jacq_bit
Jacq_disk:
 ldr x11, [sp, #0xa8]
 ldr w12, [x11]
 cbnz w12, Jacq_original
 ldrh w12, [x9, #0x30]
 cmp w12, #280
 b.ne Jacq_original
 ldrh w12, [x9, #0x32]
 cmp w12, #280
 b.ne Jacq_original
 ldrh w12, [x9, #0x2c]
 add w12, w12, #140
 cmp w12, w15
 b.ne Jacq_original
 ldrh w12, [x9, #0x2e]
 add w12, w12, #140
 cmp w12, w16
 b.ne Jacq_original
 mov w8, #16
 b Jacq_bit
Jacq_arrow:
 ldr x11, [sp, #0xa8]
 ldr w12, [x11]
 cmp w12, #0x10
 b.eq Jacq_up
 cmp w12, #0x40
 b.eq Jacq_down
 cmp w12, #0x80
 b.eq Jacq_left
 cmp w12, #0x20
 b.ne Jacq_original
 mov w8, #3
 b Jacq_rect
Jacq_up:
 mov w8, #0
 b Jacq_rect
Jacq_down:
 mov w8, #1
 b Jacq_rect
Jacq_left:
 mov w8, #2
Jacq_rect:
 adr x12, target_rects
 add x12, x12, x8, lsl #4
 add x12, x12, x8, lsl #2
 ldr w8, [x12]
 add w8, w15, w8
 ldrh w13, [x9, #0x3c]
 cmp w8, w13
 b.ne Jacq_original
 ldr w8, [x12, #4]
 add w8, w16, w8
 ldrh w13, [x9, #0x3e]
 cmp w8, w13
 b.ne Jacq_original
 ldr w8, [x12, #8]
 ldrh w13, [x9, #0x40]
 cmp w8, w13
 b.ne Jacq_original
 ldr w8, [x12, #12]
 ldrh w13, [x9, #0x42]
 cmp w8, w13
 b.ne Jacq_original
 ldr w8, [x12, #16]
Jacq_bit:
 tst w17, w8
 b.ne Jacq_original
 orr w17, w17, w8
Jacq_next:
 ldr x11, [sp, #0xa8]
 add x11, x11, #0x40
 str x11, [sp, #0xa8]
 add x9, x9, #0x70
 subs w10, w10, #1
 b.ne Jacq_loop
 cmp w17, #63
 b.ne Jacq_original
 movi v0.4s, #96
 ucvtf s0, s0
 b Jacq_finish
Jacq_original:
 mov v0.16b, v8.16b
Jacq_finish:
 ldr x9, [sp, #0xa0]
 msr fpsr, x9
 ldr x9, [sp, #0x98]
 msr nzcv, x9
 ldr x30, [sp, #0x90]
 ldr q1, [sp, #0x60]
 ldp q2, q3, [sp, #0x70]
 ldp x10, x11, [sp, #0x10]
 ldp x12, x13, [sp, #0x20]
 ldp x14, x15, [sp, #0x30]
 ldp x16, x17, [sp, #0x40]
 ldp x8, x9, [sp]
 add sp, sp, #0xb0
 BRA 0x1003BD574

.p2align 3
identities:
.long 16,532,64,532,128,532,32,532,0,536,0,537
target_rects:
.long -156,-231,311,128,1
.long -156,101,311,128,2
.long -231,-156,128,311,4
.long 101,-156,128,311,8
.p2align 3
source_table:
.long 0x3,0x43220000,0x42860000,0x2000d
.long 0xc2a20000,0xc2f00000
.long 0x43220000,0x42860000
.long 0x3f4ccccd,0x3f4ccccd
.long 0xc2a20000,0xc2f00000
.long 0x43220000,0x42860000
.long 0x42a20000,0x42060000
.long 0x4,0x43220000,0x42860000,0x3000d
.long 0xc2a20000,0x42540000
.long 0x43220000,0x42860000
.long 0x3f4ccccd,0x3f4ccccd
.long 0xc2a20000,0x42540000
.long 0x43220000,0x42860000
.long 0x42a20000,0x42060000
.long 0x5,0x42860000,0x43220000,0x1000d
.long 0xc2f00000,0xc2a20000
.long 0x42860000,0x43220000
.long 0x3f4ccccd,0x3f4ccccd
.long 0xc2f00000,0xc2a20000
.long 0x42860000,0x43220000
.long 0x42060000,0x42a20000
.long 0x6,0x42860000,0x43220000,0xd
.long 0x42540000,0xc2a20000
.long 0x42860000,0x43220000
.long 0x3f4ccccd,0x3f4ccccd
.long 0x42540000,0xc2a20000
.long 0x42860000,0x43220000
.long 0x42060000,0x42a20000
.long 0xc,0x42480000,0x42480000,0xd
.long 0xc2200000,0xc2200000
.long 0x42a00000,0x42a00000
.long 0x3f800000,0x3f800000
.long 0xc1c80000,0xc1c80000
.long 0x42480000,0x42480000
.long 0x42200000,0x42200000
.long 0xd,0x42920000,0x42920000,0x67
.long 0x42640000,0xc34c0000
.long 0x43120000,0x43120000
.long 0x3fc00000,0x3fc00000
.long 0x42a00000,0xc3470000
.long 0x43120000,0x43120000
.long 0x42920000,0x42920000
.p2align 3
target_table:
.long 0x3,0x43426666,0x42a0cccd,0x2000d
.long 0xc2c26666,0xc3100000
.long 0x43426666,0x42a0cccd
.long 0x3f4ccccd,0x3f4ccccd
.long 0xc2c26666,0xc3100000
.long 0x43426666,0x42a0cccd
.long 0x42c26666,0x4220cccd
.long 0x4,0x43426666,0x42a0cccd,0x3000d
.long 0xc2c26666,0x427e6666
.long 0x43426666,0x42a0cccd
.long 0x3f4ccccd,0x3f4ccccd
.long 0xc2c26666,0x427e6666
.long 0x43426666,0x42a0cccd
.long 0x42c26666,0x4220cccd
.long 0x5,0x42a0cccd,0x43426666,0x1000d
.long 0xc3100000,0xc2c26666
.long 0x42a0cccd,0x43426666
.long 0x3f4ccccd,0x3f4ccccd
.long 0xc3100000,0xc2c26666
.long 0x42a0cccd,0x43426666
.long 0x4220cccd,0x42c26666
.long 0x6,0x42a0cccd,0x43426666,0xd
.long 0x427e6666,0xc2c26666
.long 0x42a0cccd,0x43426666
.long 0x3f4ccccd,0x3f4ccccd
.long 0x427e6666,0xc2c26666
.long 0x42a0cccd,0x43426666
.long 0x4220cccd,0x42c26666
.long 0xc,0x42960000,0x42960000,0xd
.long 0xc2700000,0xc2700000
.long 0x42f00000,0x42f00000
.long 0x3f800000,0x3f800000
.long 0xc2160000,0xc2160000
.long 0x42960000,0x42960000
.long 0x42700000,0x42700000
.long 0xd,0x42af3333,0x42af3333,0x67
.long 0x4229999a,0xc35b0000
.long 0x432f3333,0x432f3333
.long 0x3fc00000,0x3fc00000
.long 0x4282cccd,0xc3560000
.long 0x432f3333,0x432f3333
.long 0x42af0000,0x42af0000
