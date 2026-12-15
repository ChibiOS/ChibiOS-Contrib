/*
    ChibiOS port for INGCHIPS ING916 - Copyright (C) 2026 Ricardo Arcos

    Licensed under the Apache License, Version 2.0 (the "License");
    you may not use this file except in compliance with the License.
    You may obtain a copy of the License at

        http://www.apache.org/licenses/LICENSE-2.0

    Unless required by applicable law or agreed to in writing, software
    distributed under the License is distributed on an "AS IS" BASIS,
    WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
    See the License for the specific language governing permissions and
    limitations under the License.
*/

/**
 * @file    crt0_ing916.S
 * @brief   Startup code for an app running on top of the INGCHIPS platform.
 *
 * On ING916 the chip does not boot into the app. It boots the INGCHIPS
 * platform binary (0x02002000), which owns the vector table and the BLE
 * radio. The platform then calls the app image as a function:
 *
 *   1. word 1 of the app image (Reset_Handler) is called like a C function,
 *      in thread mode, on a stack the platform chose. Its return value (r0)
 *      must point to a gen_os_driver_t.
 *   2. Later the platform calls driver->os_start(), which must never return.
 *
 * So the usual ChibiOS crt0 sequence is split in two:
 *
 *   Reset_Handler  FPU setup, .data/.bss, __early_init, constructors, then
 *                  ing916_app_entry(). Stays on the platform's stack and
 *                  returns to the platform.
 *   _ing916_os_start
 *                  The driver's os_start. Moves thread code to the ChibiOS
 *                  process stack (PSP) and exceptions to the ChibiOS main
 *                  stack (MSP), then calls main(). The platform's stack is
 *                  abandoned there, since os_start never returns.
 *
 * From main() on, the application looks like any ChibiOS application:
 * main() calls halInit() and chSysInit().
 */

#define SCB_CPACR                           0xE000ED88
#define SCB_FPCCR                           0xE000EF34
#define SCB_FPDSCR                          0xE000EF3C
#define FPCCR_ASPEN                         (1 << 31)
#define FPCCR_LSPEN                         (1 << 30)
#define CONTROL_USE_PSP                     2

                .syntax unified
                .cpu    cortex-m4
                .fpu    fpv4-sp-d16
                .thumb

/*===========================================================================*/
/* App header. The platform reads word 1 (the entry point). Word 0 is the    */
/* initial stack pointer in the CMSIS layout; the platform does not rely on  */
/* it (the SDK's own Keil startup sets it to 0), it points to the ChibiOS    */
/* exception stack in case some platform version does.                       */
/*===========================================================================*/

                .section .vectors, "ax"
                .align  2
                .globl  _vectors
_vectors:
                .long   __main_stack_end__
                .long   Reset_Handler

                .text

/*===========================================================================*/
/* App entry, called by the platform as a function.                          */
/*===========================================================================*/

                .align  2
                .thumb_func
                .globl  Reset_Handler
                .type   Reset_Handler, %function
Reset_Handler:
                push    {r4, r5, r6, lr}

                /* FPU: full access to CP10/CP11, automatic lazy stacking.
                   Lazy stacking (ASPEN|LSPEN) is what the ChibiOS ARMv7-M
                   port expects when CORTEX_USE_FPU is TRUE.*/
                movw    r1, #SCB_CPACR & 0xFFFF
                movt    r1, #SCB_CPACR >> 16
                ldr     r0, [r1]
                orr     r0, r0, #(0xF << 20)
                str     r0, [r1]
                dsb
                isb
                movw    r1, #SCB_FPCCR & 0xFFFF
                movt    r1, #SCB_FPCCR >> 16
                ldr     r0, [r1]
                orr     r0, r0, #(FPCCR_ASPEN | FPCCR_LSPEN)
                str     r0, [r1]
                movs    r0, #0
                movw    r1, #SCB_FPDSCR & 0xFFFF
                movt    r1, #SCB_FPDSCR >> 16
                str     r0, [r1]
                dsb
                isb

                /* .data initialization.*/
                ldr     r1, =__textdata_base__
                ldr     r2, =__data_base__
                ldr     r3, =__data_end__
.Ldloop:
                cmp     r2, r3
                ittt    lo
                ldrlo   r0, [r1], #4
                strlo   r0, [r2], #4
                blo     .Ldloop

                /* .bss initialization.*/
                movs    r0, #0
                ldr     r1, =__bss_base__
                ldr     r2, =__bss_end__
.Lbloop:
                cmp     r1, r2
                itt     lo
                strlo   r0, [r1], #4
                blo     .Lbloop

                /* Early (board) initialization. Clocks are already set up
                   by the platform at this point.*/
                bl      __early_init

                /* Constructors.*/
                ldr     r4, =__init_array_base__
                ldr     r5, =__init_array_end__
.Linitloop:
                cmp     r4, r5
                bge     .Lendinitloop
                ldr     r1, [r4], #4
                blx     r1
                b       .Linitloop
.Lendinitloop:

                /* Returns the gen_os_driver_t pointer in r0.*/
                bl      ing916_app_entry
                pop     {r4, r5, r6, pc}
                .size   Reset_Handler, . - Reset_Handler

/*===========================================================================*/
/* gen_os_driver_t.os_start, called by the platform, never returns.         */
/*===========================================================================*/

                .align  2
                .thumb_func
                .globl  _ing916_os_start
                .type   _ing916_os_start, %function
_ing916_os_start:
                /* Interrupts are masked until chSysInit() enables them.*/
                cpsid   i

                /* Thread code continues on the ChibiOS process stack.*/
                ldr     r0, =__process_stack_end__
                msr     PSP, r0
                movs    r0, #CONTROL_USE_PSP
                msr     CONTROL, r0
                isb

                /* Exceptions now use the ChibiOS main stack. The platform's
                   stack is no longer in use (os_start never returns).*/
                ldr     r0, =__main_stack_end__
                msr     MSP, r0
                isb

                bl      __late_init
                bl      main
                b       __default_exit
                .size   _ing916_os_start, . - _ing916_os_start

/** @} */
