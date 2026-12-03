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
        .global Und_Handler
        .type Und_Handler, %function
Und_Handler:
        b       gdb_arm_undefined_entry
        .size Und_Handler, . - Und_Handler

        .global gdb_arm_capture_test
        .type gdb_arm_capture_test, %function
gdb_arm_capture_test:
        stmdb   sp!, {r4-r12, lr}
        ldr     r0, =gdb_arm_capture_expected_sp
        str     sp, [r0]
        mov     r0, #0x10
        mov     r1, #0x11
        mov     r2, #0x12
        mov     r3, #0x13
        mov     r4, #0x14
        mov     r5, #0x15
        mov     r6, #0x16
        mov     r7, #0x17
        mov     r8, #0x18
        mov     r9, #0x19
        mov     r10, #0x1a
        mov     r11, #0x1b
        mov     r12, #0x1c
        mov     lr, #0x5e
        cmp     r0, r0
        .global gdb_arm_capture_test_trap
gdb_arm_capture_test_trap:
        .word   0xe7f000f0
        stmdb   sp!, {r0-r12, lr}
        mrs     r1, cpsr
        mov     r0, sp
        add     r2, sp, #56
        bl      gdb_arm_capture_test_check
        add     sp, sp, #56
        ldmia   sp!, {r4-r12, lr}
        bx      lr
        .size gdb_arm_capture_test, . - gdb_arm_capture_test

        .global gdb_arm_thumb_capture_test
        .type gdb_arm_thumb_capture_test, %function
gdb_arm_thumb_capture_test:
        stmdb   sp!, {r4-r12, lr}
        ldr     r0, =gdb_arm_capture_expected_sp
        str     sp, [r0]
        mov     r1, #0x11
        mov     r2, #0x12
        mov     r3, #0x13
        mov     r4, #0x14
        mov     r5, #0x15
        mov     r6, #0x16
        mov     r7, #0x17
        mov     r8, #0x18
        mov     r9, #0x19
        mov     r10, #0x1a
        mov     r11, #0x1b
        mov     r12, #0x1c
        ldr     lr, =gdb_arm_thumb_capture_start
        bx      lr
        .thumb
        .thumb_func
gdb_arm_thumb_capture_start:
        movs    r0, #0x5e
        mov     lr, r0
        movs    r0, #0x10
        cmp     r0, r0
        .global gdb_arm_thumb_capture_test_trap
gdb_arm_thumb_capture_test_trap:
        .hword  0xde00
        push    {r0-r7}
        mov     r0, r8
        mov     r1, r9
        mov     r2, r10
        mov     r3, r11
        mov     r4, r12
        mov     r5, lr
        push    {r0-r5}
        ldr     r0, =gdb_arm_thumb_capture_return
        bx      r0
        .arm
        .balign 4
gdb_arm_thumb_capture_return:
        mrs     r1, cpsr
        mov     r0, sp
        add     r2, sp, #56
        bl      gdb_arm_thumb_capture_test_check
        add     sp, sp, #56
        ldmia   sp!, {r4-r12, lr}
        bx      lr
        .size gdb_arm_thumb_capture_test, . - gdb_arm_thumb_capture_test

        .global gdb_arm_privileged_capture_test
        .type gdb_arm_privileged_capture_test, %function
gdb_arm_privileged_capture_test:
        stmdb   sp!, {r4-r12, lr}
        mrs     r1, cpsr
        orr     r2, r1, #0xc0
        msr     cpsr_c, r2
        ldr     r2, =gdb_arm_privileged_original_cpsr
        str     r1, [r2]
        ldr     r2, =gdb_arm_privileged_expected_mode
        str     r0, [r2]
        orr     r0, r0, #0xc0
        msr     cpsr_c, r0
        ldr     r0, =gdb_arm_capture_expected_sp
        str     sp, [r0]
        ldr     r0, =gdb_arm_privileged_saved_lr
        str     lr, [r0]
        ldr     r0, =gdb_arm_privileged_expected_mode
        ldr     r0, [r0]
        cmp     r0, #0x11
        ldreq   r0, =gdb_arm_privileged_saved_fiq
        stmiaeq r0, {r8-r12}
        mov     r0, #0x10
        mov     r1, #0x11
        mov     r2, #0x12
        mov     r3, #0x13
        mov     r4, #0x14
        mov     r5, #0x15
        mov     r6, #0x16
        mov     r7, #0x17
        mov     r8, #0x18
        mov     r9, #0x19
        mov     r10, #0x1a
        mov     r11, #0x1b
        mov     r12, #0x1c
        mov     lr, #0x5e
        cmp     r0, r0
        .global gdb_arm_privileged_capture_test_trap
gdb_arm_privileged_capture_test_trap:
        .word   0xe7f000f0
        stmdb   sp!, {r0-r12, lr}
        mrs     r1, cpsr
        mov     r0, sp
        add     r2, sp, #56
        ldr     r3, =gdb_arm_privileged_expected_mode
        ldr     r3, [r3]
        cmp     r3, #0x11
        ldreq   r3, =gdb_arm_privileged_saved_fiq
        ldmiaeq r3, {r8-r12}
        ldr     r3, =gdb_arm_privileged_saved_lr
        ldr     lr, [r3]
        add     sp, sp, #56
        msr     cpsr_c, #0xdf
        bl      gdb_arm_capture_test_check
        ldr     r1, =gdb_arm_privileged_original_cpsr
        ldr     r1, [r1]
        msr     cpsr_c, r1
        ldmia   sp!, {r4-r12, lr}
        bx      lr
        .size gdb_arm_privileged_capture_test, . - gdb_arm_privileged_capture_test
