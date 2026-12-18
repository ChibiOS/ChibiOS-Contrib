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

        .global gdb_usb_inspect_trap
        .type gdb_usb_inspect_trap, %function
gdb_usb_inspect_trap:
        .word   0xe7f000f0
        bx      lr
        .size gdb_usb_inspect_trap, . - gdb_usb_inspect_trap
