// Phase21.6 experimental only. Linked by build_graphics_wait.py.
// Sidecar: cond[48], owner[8], cond_wait[8], admission[4], padding[12].
.text
.p2align 2
init:
 stp x19, x20, [sp, #-48]!
 stp x21, x30, [sp, #16]
 mov w21, w0 // native mutex_init result; constructor's X19 is the object
 CELL x20
1:
 ldaxr x8, [x20]
 cbnz x8, existing
 mov x9, #1
 stlxr w10, x9, [x20]
 cbnz w10, 1b
 cbnz w21, failed
 mov x0, #-2 // RTLD_DEFAULT, Darwin
 adr x1, wait_name
 CALL 0x100496cf8
 cbz x0, failed
 mov x21, x0
 mov x0, #80
 CALL 0x100496d94
 cbz x0, failed
 stp xzr, xzr, [x0]
 stp xzr, xzr, [x0, #16]
 stp xzr, xzr, [x0, #32]
 stp xzr, xzr, [x0, #48]
 stp xzr, xzr, [x0, #64]
 str x19, [x0, #48]
 str x21, [x0, #56]
 str x0, [sp, #32]
 mov x1, #0
 CALL 0x100496e3c
 cbnz w0, failed
 ldr x9, [sp, #32]
 mov w8, #1
 str w8, [x9, #64]
 stlr x9, [x20]
 b init_done
existing:
 clrex
 cmp x8, #4096
 b.lo init_done
 add x8, x8, #64
 stlr wzr, [x8] // permanently stop admission; notifications remain enabled
 b init_done
failed:
 mov x9, #2
 stlr x9, [x20] // sticky failure: never bind a subsequent constructor
init_done:
 ldp x21, x30, [sp, #16]
 ldp x19, x20, [sp], #48
 mov x8, #0 // displaced instruction
 ret
wait:
 stp x19, x20, [sp, #-48]!
 stp x21, x22, [sp, #16]
 stp x29, x30, [sp, #32]
 mov x29, sp
 mov x19, x0
 add x22, x19, #196
register_waiter:
 ldaxr w8, [x22]
 add w8, w8, #1
 stlxr w9, w8, [x22]
 cbnz w9, register_waiter
 CELL x20
 ldar x20, [x20]
 cmp x20, #4096
 b.lo fallback
 ldr x8, [x20, #48]
 cmp x8, x19
 b.ne fallback
 add x8, x20, #64
 ldar w8, [x8]
 cbz w8, fallback
 add x21, x19, #80
 mov x0, x21
 CALL 0x100496e90
predicate:
 ldrb w8, [x19, #9]
 cbz w8, unlock
 mov x0, x20
 mov x1, x21
 ldr x8, [x20, #56]
 blr x8
 cbz w0, predicate
 add x8, x20, #64
 stlr wzr, [x8] // wait error: close new admission, retain broadcasts
 mov x0, x21
 CALL 0x100496e9c
 b fallback
unlock:
 mov x0, x21
 CALL 0x100496e9c
 b unregister_waiter
fallback:
 ldrb w8, [x19, #9]
 cbz w8, unregister_waiter
 add x21, x19, #80
poll:
 mov x0, x21
 CALL 0x100496e90
 mov x0, x21
 CALL 0x100496e9c
 ldrb w8, [x19, #9]
 cbnz w8, poll
unregister_waiter:
 ldaxr w8, [x22]
 sub w8, w8, #1
 stlxr w9, w8, [x22]
 cbnz w9, unregister_waiter
 mov w0, #0
 ldp x29, x30, [sp, #32]
 ldp x21, x22, [sp, #16]
 ldp x19, x20, [sp], #48
 ret
complete:
 stp x19, x30, [sp, #-16]!
 mov x19, x0
 strb wzr, [x19, #9]
 CELL x8
 ldar x8, [x8]
 cmp x8, #4096
 b.lo release
 ldr x9, [x8, #48]
 cmp x9, x19
 b.ne release
 mov x0, x8
 CALL 0x100496e24
release:
 add x0, x19, #80
 CALL 0x100496e9c
 mov x0, #0
 ldp x19, x30, [sp], #16
 ret
observe:
 add x8, x0, #196
 ldar w8, [x8]
 cmp w8, #0
 cset w0, ne
 ret
wait_name:
 .asciz "pthread_cond_wait"
 .p2align 2
