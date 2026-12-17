// Phase22.3: reconcile six joystick rectangles before native input dispatch.
// Hook3BCBA0; original prologue is reproduced at refresh_done. x0=QuestPad.
// Own stack storage. Requires eligible/match in ipad_joystick.s.
.p2align 2
refresh:
 sub sp, sp, #0x800
 stp x0, x1, [sp, #0x00]
 stp x2, x3, [sp, #0x10]
 stp x4, x5, [sp, #0x20]
 stp x6, x7, [sp, #0x30]
 stp x8, x9, [sp, #0x40]
 stp x10, x11, [sp, #0x50]
 stp x12, x13, [sp, #0x60]
 stp x14, x15, [sp, #0x70]
 stp x16, x17, [sp, #0x80]
 stp x18, x19, [sp, #0x90]
 stp x20, x21, [sp, #0xa0]
 stp x22, x23, [sp, #0xb0]
 stp x24, x25, [sp, #0xc0]
 stp x26, x27, [sp, #0xd0]
 stp x28, x29, [sp, #0xe0]
 str x30, [sp, #0xf0]
 mrs x9, NZCV
 str x9, [sp, #0xf8]
 mrs x9, FPSR
 str x9, [sp, #0x398]
 stp q0, q1, [sp, #0x100]
 stp q2, q3, [sp, #0x120]
 stp q4, q5, [sp, #0x140]
 stp q6, q7, [sp, #0x160]
 stp q8, q9, [sp, #0x180]
 stp q10, q11, [sp, #0x1a0]
 stp q12, q13, [sp, #0x1c0]
 stp q14, q15, [sp, #0x1e0]
 stp q16, q17, [sp, #0x200]
 stp q18, q19, [sp, #0x220]
 stp q20, q21, [sp, #0x240]
 stp q22, q23, [sp, #0x260]
 stp q24, q25, [sp, #0x280]
 stp q26, q27, [sp, #0x2a0]
 stp q28, q29, [sp, #0x2c0]
 stp q30, q31, [sp, #0x2e0]
 mov x19, x0
 cbz x19, refresh_done
 ADDR x9 0x100618358
 ldr x22, [x9]
 cbz x22, refresh_done
 ldr x22, [x22]
 cbz x22, refresh_done
 ldr x23, [x22, #0x12e8]
 cbz x23, refresh_done
 ldr w26, [x22, #0x15a4]
 sub w9, w26, #6
 cmp w9, #58
 b.hi refresh_done
 ldr w9, [x22, #0x12e0]
 cmp w9, #23
 b.hi refresh_done
 cmp w9, #22
 b.eq refresh_done
 adr x10, refresh_layout_counts
 ldrb w11, [x10, x9]
 cmp w26, w11
 b.ne refresh_done
 ADDR x24 0x100730ae8
 ldr x24, [x24, x9, lsl #3]
 cbz x24, refresh_done
 ADDR x21 0x1061007e0
 mov w25, #0
 mov w27, #0
// Role pointers+300..32F, compact pointers+330..35F. No active writes yet.
refresh_gather:
 add x20, x24, x25, lsl #6
 ldrsw x9, [x20, #0xc]
 cmp x9, #96
 b.hs refresh_done
 add x4, x21, x9, lsl #7
 bl match
 tbnz w8, #31, refresh_next
 cmp w8, #5
 b.hi refresh_done
 mov w9, #1
 lsl w9, w9, w8
 tst w27, w9
 b.ne refresh_done
 orr w27, w27, w9
 mov w9, #0x70
 madd x10, x25, x9, x23
 add x11, sp, #0x300
 str x10, [x11, x8, lsl #3]
 add x11, sp, #0x330
 str x20, [x11, x8, lsl #3]
refresh_next:
 add w25, w25, #1
 cmp w25, w26
 b.lo refresh_gather
 cmp w27, #63
 b.ne refresh_done
 bl eligible
 mov w28, w8
 ldr x9, [sp, #0x320]
 ldr w10, [x9, #0x30]
 mov w11, #192
 movk w11, #192, lsl #16
 cmp w10, w11
 b.ne refresh_original_circle
 ldr x9, [sp, #0x328]
 ldr w10, [x9, #0x30]
 mov w11, #280
 movk w11, #280, lsl #16
 cmp w10, w11
 b.ne refresh_rebuild
 cbz w28, refresh_rebuild
// Eligible groups also follow coherent native anchor/height reconstruction.
 ADDR x10 0x1006181c8
 ldr x10, [x10]
 ldr x10, [x10]
 ldr s0, [x10, #0x16c]
 fcvtzu w12, s0
 sub w12, w12, #274
 str w12, [sp, #0x394]
 ldrh w10, [x9, #0x2c]
 cmp w10, #208
 b.ne refresh_rebuild
 ldrh w10, [x9, #0x2e]
 add w10, w10, #140
 cmp w10, w12
 b.ne refresh_rebuild
 mov w25, #0
 adr x27, refresh_arrow_expected
refresh_verify_arrows:
 add x9, sp, #0x300
 ldr x9, [x9, x25, lsl #3]
 add x10, x27, x25, lsl #4
 ldp w11, w13, [x10]
 add w11, w11, #348
 ldr w12, [sp, #0x394]
 add w13, w13, w12
 ldrh w12, [x9, #0x3c]
 cmp w11, w12
 b.ne refresh_rebuild
 ldrh w12, [x9, #0x3e]
 cmp w13, w12
 b.ne refresh_rebuild
 ldr w11, [x10, #8]
 ldrh w12, [x9, #0x40]
 cmp w11, w12
 b.ne refresh_rebuild
 ldr w11, [x10, #12]
 ldrh w12, [x9, #0x42]
 cmp w11, w12
 b.ne refresh_rebuild
 add w25, w25, #1
 cmp w25, #4
 b.lo refresh_verify_arrows
 b refresh_done
refresh_original_circle:
 cbnz w28, refresh_rebuild
 mov w11, #128
 movk w11, #128, lsl #16
 cmp w10, w11
 b.ne refresh_rebuild
 ldr x9, [sp, #0x328]
 ldr w10, [x9, #0x30]
 mov w11, #233
 movk w11, #233, lsl #16
 cmp w10, w11
 b.ne refresh_rebuild
 mov w25, #0
refresh_verify_original_arrows:
 add x9, sp, #0x300
 ldr x9, [x9, x25, lsl #3]
 ldr w10, [x9, #0x40]
 cmp w25, #2
 b.hs refresh_original_vertical
 mov w11, #259
 movk w11, #107, lsl #16
 b refresh_original_compare
refresh_original_vertical:
 mov w11, #107
 movk w11, #259, lsl #16
refresh_original_compare:
 cmp w10, w11
 b.ne refresh_rebuild
 add w25, w25, #1
 cmp w25, #4
 b.lo refresh_verify_original_arrows
 b refresh_done
refresh_rebuild:
// Snapshot visual displacement, then construct all new rectangles privately.
 ldr x9, [sp, #0x320]
 ldr x10, [x9, #0x2c]
 str x10, [sp, #0x360]
 ldr x9, [sp, #0x328]
 ldrh w10, [x9, #0x2c]
 ldrh w11, [x9, #0x30]
 add w10, w10, w11, lsr #1
 ldrh w11, [x9, #0x2e]
 ldrh w12, [x9, #0x32]
 add w11, w11, w12, lsr #1
 str w10, [sp, #0x368]
 str w11, [sp, #0x36c]
 mov w25, #0
refresh_convert:
 add x9, sp, #0x300
 ldr x9, [x9, x25, lsl #3]
 mov w10, #0x70
 add x26, sp, #0x400
 madd x26, x25, x10, x26
 mov x10, x26
 mov w11, #7
refresh_clone:
 ldp x12, x13, [x9], #16
 stp x12, x13, [x10], #16
 subs w11, w11, #1
 b.ne refresh_clone
 mov x0, x26
 add x9, sp, #0x330
 ldr x1, [x9, x25, lsl #3]
 CALL 0x1003a35a4
 add w25, w25, #1
 cmp w25, #6
 b.lo refresh_convert
// Preserve circle center displacement when either quad size or origin changes.
 add x9, sp, #0x630
 ldrh w10, [x9, #0x2c]
 ldrh w11, [x9, #0x30]
 add w10, w10, w11, lsr #1
 ldrh w11, [x9, #0x2e]
 ldrh w12, [x9, #0x32]
 add w11, w11, w12, lsr #1
 ldr w12, [sp, #0x368]
 ldr w13, [sp, #0x36c]
 sub w10, w10, w12
 sub w11, w11, w13
 add x9, sp, #0x5c0
 ldrh w12, [sp, #0x360]
 ldrh w13, [sp, #0x364]
 add w12, w12, w13, lsr #1
 ldrh w13, [x9, #0x30]
 sub w12, w12, w13, lsr #1
 add w12, w12, w10
 strh w12, [x9, #0x2c]
 ldrh w13, [sp, #0x362]
 ldrh w14, [sp, #0x366]
 add w13, w13, w14, lsr #1
 ldrh w14, [x9, #0x32]
 sub w13, w13, w14, lsr #1
 add w13, w13, w11
 strh w13, [x9, #0x2e]
 and w12, w12, #0xffff
 and w13, w13, #0xffff
 ucvtf s0, w12
 ucvtf s1, w13
 stp s0, s1, [x19, #0x48]
 mov w25, #0
refresh_publish:
 mov w9, #0x70
 add x10, sp, #0x400
 madd x10, x25, x9, x10
 add x10, x10, #0x2c
 add x9, sp, #0x300
 ldr x9, [x9, x25, lsl #3]
 add x9, x9, #0x2c
 ldp x11, x12, [x10]
 ldr x13, [x10, #16]
 stp x11, x12, [x9]
 str x13, [x9, #16]
 add w25, w25, #1
 cmp w25, #6
 b.lo refresh_publish
refresh_done:
 ldp q0, q1, [sp, #0x100]
 ldp q2, q3, [sp, #0x120]
 ldp q4, q5, [sp, #0x140]
 ldp q6, q7, [sp, #0x160]
 ldp q8, q9, [sp, #0x180]
 ldp q10, q11, [sp, #0x1a0]
 ldp q12, q13, [sp, #0x1c0]
 ldp q14, q15, [sp, #0x1e0]
 ldp q16, q17, [sp, #0x200]
 ldp q18, q19, [sp, #0x220]
 ldp q20, q21, [sp, #0x240]
 ldp q22, q23, [sp, #0x260]
 ldp q24, q25, [sp, #0x280]
 ldp q26, q27, [sp, #0x2a0]
 ldp q28, q29, [sp, #0x2c0]
 ldp q30, q31, [sp, #0x2e0]
 ldr x9, [sp, #0x398]
 msr FPSR, x9
 ldr x9, [sp, #0xf8]
 msr NZCV, x9
 ldp x0, x1, [sp, #0x00]
 ldp x2, x3, [sp, #0x10]
 ldp x4, x5, [sp, #0x20]
 ldp x6, x7, [sp, #0x30]
 ldp x8, x9, [sp, #0x40]
 ldp x10, x11, [sp, #0x50]
 ldp x12, x13, [sp, #0x60]
 ldp x14, x15, [sp, #0x70]
 ldp x16, x17, [sp, #0x80]
 ldp x18, x19, [sp, #0x90]
 ldp x20, x21, [sp, #0xa0]
 ldp x22, x23, [sp, #0xb0]
 ldp x24, x25, [sp, #0xc0]
 ldp x26, x27, [sp, #0xd0]
 ldp x28, x29, [sp, #0xe0]
 ldr x30, [sp, #0xf0]
 add sp, sp, #0x800
 stp x24, x23, [sp, #-0x40]!
 BRA 0x1003bcba4
.p2align 2
refresh_arrow_expected:
 .word -156, -231, 311, 128
 .word -156, 101, 311, 128
 .word -231, -156, 128, 311
 .word 101, -156, 128, 311
refresh_layout_counts:
 .byte 20,15,16,17,16,16,13,16,13,13,13,13,13,15,17,15,15,15,8,8,9,13,7,20
