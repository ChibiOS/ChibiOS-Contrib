/*
    ChibiOS - Copyright (C) 2026 Xael South.

    Licensed under the Apache License, Version 2.0 (the "License");
    you may not use this file except in compliance with the License.
    You may obtain a copy of the License at

        http://www.apache.org/licenses/LICENSE-2.0
*/

        .syntax unified
        .text
        .arm
        .balign 4
        .global gdb_arm_undefined_entry
        .type gdb_arm_undefined_entry, %function
gdb_arm_undefined_entry:
        msr     cpsr_c, #0xdb
        /* Context, original SPSR, and banked UND LR. */
        sub     sp, sp, #80
        stmia   sp, {r0-r12}

        mrs     r0, spsr
        str     r0, [sp, #64]
        str     r0, [sp, #68]
        str     lr, [sp, #72]
        and     r1, r0, #0x1f
        cmp     r1, #0x10
        cmpne   r1, #0x1f
        beq     1f
        cmp     r1, #0x11
        cmpne   r1, #0x12
        cmpne   r1, #0x13
        cmpne   r1, #0x17
        bne     _unhandled_exception

        mov     r4, sp
        orr     r2, r1, #0xc0
        msr     cpsr_c, r2
        str     sp, [r4, #52]
        str     lr, [r4, #56]
        cmp     r1, #0x11
        addeq   r2, r4, #32
        stmiaeq r2, {r8-r12}
        msr     cpsr_c, #0xdb
        b       2f

1:
        add     r1, sp, #52
        stmia   r1, {sp, lr}^
        nop
2:
        ldr     r1, [sp, #72]
        tst     r0, #0x20
        subeq   r1, r1, #4
        subne   r1, r1, #2
        str     r1, [sp, #60]

        mov     r0, sp
        bl      gdb_arm_undefined_handler
        cmp     r0, #0
        beq     _unhandled_exception

        ldr     r0, [sp, #64]
        ldr     r1, [sp, #68]
        eor     r2, r0, r1
        /* Do not change the processor mode, interrupt masks or ISA state. */
        bic     r2, r2, #0xf8000000
        cmp     r2, #0
        bne     _unhandled_exception
        ldr     r2, [sp, #60]
        tst     r0, #0x20
        bne     3f
        tst     r2, #3
        bne     _unhandled_exception
        b       4f
3:
        tst     r2, #1
        bne     _unhandled_exception
4:
        msr     spsr_cxsf, r0

        and     r3, r0, #0x1f
        cmp     r3, #0x10
        cmpne   r3, #0x1f
        beq     5f
        mov     r4, sp
        orr     r1, r3, #0xc0
        msr     cpsr_c, r1
        ldr     sp, [r4, #52]
        ldr     lr, [r4, #56]
        cmp     r3, #0x11
        addeq   r1, r4, #32
        ldmiaeq r1, {r8-r12}
        msr     cpsr_c, #0xdb
        b       6f
5:
        add     r1, sp, #52
        ldmia   r1, {sp, lr}^
        nop
6:
        /* Exception return restores CPSR from SPSR and selects the banked SP. */
        ldr     r2, [sp, #60]
        str     r2, [sp, #52]
        mov     lr, sp
        add     sp, sp, #80
        ldmia   lr, {r0-r12, pc}^
        .size gdb_arm_undefined_entry, . - gdb_arm_undefined_entry
