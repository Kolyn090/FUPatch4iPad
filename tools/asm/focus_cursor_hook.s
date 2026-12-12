// MHFU 1.00.11: anchor-free embedded cursor coordinates, iPad profile only.
// Hook 0x1003698BC; helper 0x10049ED00; return 0x1003698C0.
// x23 is the byte offset in the eleven-record g85..g95 descriptor loop.
// x20 is the corresponding geometry. Output pointers belong to this Cockpit.
// Preserve every scratch GPR, the complete SIMD registers and incoming NZCV.
// Only the four coordinate halfwords of g89..g93 may change.

.text
.p2align 2
.globl _focus_cursor_hook
_focus_cursor_hook:
    sub     sp, sp, #0x70
    stp     x8, x9, [sp]
    stp     x10, x11, [sp, #0x10]
    stp     q0, q1, [sp, #0x20]
    str     q2, [sp, #0x40]
    mrs     x8, NZCV
    str     x8, [sp, #0x60]

    cmp     x23, #0x1c0
    b.eq    Lg89
    cmp     x23, #0x230
    b.eq    Lg90
    cmp     x23, #0x2a0
    b.eq    Lg91
    cmp     x23, #0x310
    b.eq    Lg92
    cmp     x23, #0x380
    b.ne    Ldone
    mov     w9, #0x2e80             // geometry 93 * 0x80
    b       Lidentity
Lg89:
    mov     w9, #0x2c80
    b       Lidentity
Lg90:
    mov     w9, #0x2d00
    b       Lidentity
Lg91:
    mov     w9, #0x2d80
    b       Lidentity
Lg92:
    mov     w9, #0x2e00
Lidentity:
    // ADRP x8, 0x106100000. The complete helper stays in page 0x10049E000.
    .inst   0xd002e308
    add     x8, x8, #0x7e0
    add     x8, x8, x9
    cmp     x20, x8
    b.ne    Ldone
    ldr     w8, [x20]
    cmp     w8, #97
    b.ne    Ldone
    ldp     w8, w10, [x20, #0x30]
    mov     w11, #0xbf800000        // both multipliers must be exactly -1.0f
    cmp     w8, w11
    b.ne    Ldone
    cmp     w10, w11
    b.ne    Ldone

    // GeResource GOT -> singleton slot -> object. This is the same scale field
    // returned by 0x100359D8C, already consumed by both preceding calculations.
    .inst   0xd0000bc8              // ADRP x8, 0x100618000
    ldr     x8, [x8, #0x158]
    ldr     x8, [x8]
    ldr     s0, [x8, #0x16d0]

    // Primary calculation has unit multipliers. Alternate calculation selects
    // +0x40/+0x44 for these verified negative multipliers. Omit anchor addition
    // BEFORE FCVTZS; never subtract from already truncated descriptor output.
    ldr     s1, [x20, #0x10]
    fmul    s2, s0, s1
    fcvtzs  w8, s2
    ldr     x9, [sp, #0x88]         // entry SP+0x18: first primary X pointer
    add     x9, x9, x23
    strh    w8, [x9]
    ldr     s1, [x20, #0x14]
    fmul    s2, s0, s1
    fcvtzs  w8, s2
    add     x9, x25, x23
    strh    w8, [x9]
    ldr     s1, [x20, #0x40]
    fmul    s2, s0, s1
    fcvtzs  w8, s2
    add     x9, x28, x23
    strh    w8, [x9]
    ldr     s1, [x20, #0x44]
    fmul    s2, s0, s1
    fcvtzs  w8, s2
    add     x9, x21, x23
    strh    w8, [x9]

Ldone:
    ldr     x8, [sp, #0x60]
    msr     NZCV, x8
    ldr     q2, [sp, #0x40]
    ldp     q0, q1, [sp, #0x20]
    ldp     x10, x11, [sp, #0x10]
    ldp     x8, x9, [sp]
    add     sp, sp, #0x70
    add     x23, x23, #0x70         // displaced instruction, exactly once
    .inst   0x17fb2aa7              // B 0x1003698C0 (validated by builder/tests)
