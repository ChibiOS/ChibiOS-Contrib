/*
    ChibiOS - Copyright (C) 2026 Fabien Poussin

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
 * @file    GCC/booke.h
 * @brief   VLE to Book-E mnemonics translation.
 * @details The ChibiOS e200 assembler modules are written using VLE
 *          mnemonics. This header is included before those modules when VLE
 *          is disabled and defines the used mnemonics as macros expanding to
 *          the equivalent Book-E instructions. This allows to use compilers
 *          without VLE support on the cores able to run both encodings.
 * @note    Only the mnemonics used by the ChibiOS modules are defined.
 *
 * @addtogroup PPC_GCC_CORE
 * @{
 */

#ifndef BOOKE_H
#define BOOKE_H

#if !defined(__DOXYGEN__)

        .machine    "booke"

        /*
         * Immediate values.
         */
        .macro      e_lis       rd, value:vararg
        lis         \rd, \value
        .endm

        .macro      e_li        rd, value:vararg
        li          \rd, \value
        .endm

        .macro      se_li       rd, value:vararg
        li          \rd, \value
        .endm

        .macro      e_or2i      rd, value:vararg
        ori         \rd, \rd, \value
        .endm

        .macro      e_and2i.    rd, value:vararg
        andi.       \rd, \rd, \value
        .endm

        /*
         * Integer operations. Note, "addi" cannot be used for the two
         * operands forms, it would read R0 as the constant zero, "addic" does
         * not have this limitation but it alters XER[CA].
         */
        .macro      se_addi     rx, value:vararg
        addic       \rx, \rx, \value
        .endm

        .macro      se_subi     rx, value:vararg
        addic       \rx, \rx, -(\value)
        .endm

        .macro      e_addi      rd, ra, value:vararg
        addi        \rd, \ra, \value
        .endm

        .macro      e_subi      rd, ra, value:vararg
        addi        \rd, \ra, -(\value)
        .endm

        .macro      se_bclri    rx, n
        rlwinm      \rx, \rx, 0, (\n + 1) & 31, (\n + 31) & 31
        .endm

        .macro      se_cmpi     rx, value:vararg
        cmpwi       \rx, \value
        .endm

        .macro      se_cmpl     rx, ry
        cmplw       \rx, \ry
        .endm

        /*
         * Load and store operations.
         */
        .macro      se_lwz      rd, ea:vararg
        lwz         \rd, \ea
        .endm

        .macro      e_lwz       rd, ea:vararg
        lwz         \rd, \ea
        .endm

        .macro      e_lmw       rd, ea:vararg
        lmw         \rd, \ea
        .endm

        .macro      se_stw      rs, ea:vararg
        stw         \rs, \ea
        .endm

        .macro      e_stw       rs, ea:vararg
        stw         \rs, \ea
        .endm

        .macro      e_stwu      rs, ea:vararg
        stwu        \rs, \ea
        .endm

        .macro      e_stmw      rs, ea:vararg
        stmw        \rs, \ea
        .endm

        /*
         * Branches.
         */
        .macro      se_b        label
        b           \label
        .endm

        .macro      e_b         label
        b           \label
        .endm

        .macro      e_bl        label
        bl          \label
        .endm

        .macro      se_beq      label
        beq         \label
        .endm

        .macro      se_bne      label
        bne         \label
        .endm

        .macro      se_bge      label
        bge         \label
        .endm

        .macro      se_blr
        blr
        .endm

        .macro      se_bctrl
        bctrl
        .endm

        /*
         * System operations.
         */
        .macro      se_isync
        isync
        .endm

        .macro      se_rfi
        rfi
        .endm

#endif /* !defined(__DOXYGEN__) */

#endif /* BOOKE_H */

/** @} */
