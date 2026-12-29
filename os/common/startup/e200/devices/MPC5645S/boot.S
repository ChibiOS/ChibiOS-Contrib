/*
    ChibiOS - Copyright (C) 2006..2018 Giovanni Di Sirio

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
 * @file    MPC5645S/boot.S
 * @brief   MPC5645S boot-related code.
 *
 * @addtogroup PPC_BOOT
 * @{
 */

#include "boot.h"

#if !defined(__DOXYGEN__)

        /* BAM record.*/
        .section    .boot, "ax"

        .long       BOOT_RCHW
        .long       _reset_address

        .align      2
        .globl      _reset_address
        .type       _reset_address, @function
_reset_address:
#if BOOT_PERFORM_CORE_INIT
        e_bl        _coreinit
#endif
        e_bl        _ivinit
        e_b         _boot_address

#if BOOT_PERFORM_CORE_INIT
        /*
         * Core initialization, no RAM is used, the LR register is preserved
         * in R12.
         * Note, after a reset the MMU maps just the 4kB page containing the
         * reset address, all the code and data in this section must fit in it.
         * A debugger can also start the code with a different mapping, only
         * the address space 0 is assumed to be in use.
         */
        .align      2
_coreinit:
        mflr        r12
        wrteei      0

        /*
         * Finding the TLB entry mapping this code.
         */
        se_li       r3, 0
        mtspr       48, r3         /* PID0 */
        mtspr       630, r3        /* MAS6 */
        se_isync
        e_bl        .getpc
.getpc:
        mflr        r3
        tlbsx       0, r3
        mfspr       r4, 624        /* MAS0 */
        e_lis       r5, MAS0_ESEL_MASK@h
        and         r4, r4, r5
        e_lis       r5, MAS0_TBLMAS_TBL@h
        or          r4, r4, r5     /* R4 = MAS0 of the current entry.      */

        /*
         * The temporary mapping uses the last TLB entry or the previous one
         * if the last entry is the one in use.
         */
        e_lis       r5, (MAS0_TBLMAS_TBL | MAS0_ESEL(15))@h
        se_cmpl     r4, r5
        se_bne      .tlbtemp
        e_lis       r5, (MAS0_TBLMAS_TBL | MAS0_ESEL(14))@h
.tlbtemp:
        mtspr       624, r5        /* MAS0, R5 = temporary entry.          */
        e_lis       r3, TLBT_MAS1@h
        e_or2i      r3, TLBT_MAS1@l
        mtspr       625, r3        /* MAS1 */
        e_lis       r3, TLBT_MAS2@h
        e_or2i      r3, TLBT_MAS2@l
        mtspr       626, r3        /* MAS2 */
        e_lis       r3, TLBT_MAS3@h
        e_or2i      r3, TLBT_MAS3@l
        mtspr       627, r3        /* MAS3 */
        tlbwe
        se_isync

        /*
         * Switching to the address space 1.
         */
        mfmsr       r11            /* R11 = MSR for address space 0.       */
        se_li       r3, MSR_IS | MSR_DS
        or          r3, r11, r3
        mtspr       27, r3         /* SRR1 */
        e_lis       r3, .as1@h
        e_or2i      r3, .as1@l
        mtspr       26, r3         /* SRR0 */
        se_rfi
        .align      2
.as1:

        /*
         * Invalidating all the TLB entries except the temporary one.
         */
        se_li       r3, 0
        mtspr       625, r3        /* MAS1 */
        mtspr       626, r3        /* MAS2 */
        mtspr       627, r3        /* MAS3 */
        e_lis       r4, (MAS0_TBLMAS_TBL | MAS0_ESEL(0))@h
        e_lis       r6, MAS0_ESEL(1)@h
        e_lis       r7, (MAS0_TBLMAS_TBL | MAS0_ESEL(16))@h
.tlbinv:
        se_cmpl     r4, r5
        se_beq      .tlbskip
        mtspr       624, r4        /* MAS0 */
        tlbwe
.tlbskip:
        add         r4, r4, r6
        se_cmpl     r4, r7
        se_bne      .tlbinv

        /*
         * Final TLB entries.
         */
        e_lis       r4, .tlbtable@h
        e_or2i      r4, .tlbtable@l
        e_lis       r6, .tlbtable_end@h
        e_or2i      r6, .tlbtable_end@l
.tlbset:
        se_lwz      r3, 0(r4)
        mtspr       624, r3        /* MAS0 */
        se_lwz      r3, 4(r4)
        mtspr       625, r3        /* MAS1 */
        se_lwz      r3, 8(r4)
        mtspr       626, r3        /* MAS2 */
        se_lwz      r3, 12(r4)
        mtspr       627, r3        /* MAS3 */
        tlbwe
        se_addi     r4, 16
        se_cmpl     r4, r6
        se_bne      .tlbset
        se_isync

        /*
         * Back to the address space 0, now using the final mapping.
         */
        mtspr       27, r11        /* SRR1 */
        e_lis       r3, .as0@h
        e_or2i      r3, .as0@l
        mtspr       26, r3         /* SRR0 */
        se_rfi
        .align      2
.as0:

        /*
         * Invalidating the temporary mapping.
         */
        se_li       r3, 0
        mtspr       624, r5        /* MAS0 */
        mtspr       625, r3        /* MAS1 */
        mtspr       626, r3        /* MAS2 */
        mtspr       627, r3        /* MAS3 */
        tlbwe
        se_isync

        /*
         * RAM clearing, this device requires a write to all RAM location in
         * order to initialize the ECC detection hardware. The writes must be
         * 64 bits wide, this is the case for store multiple instructions.
         */
        .irp        n, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31
        xor         r\n, r\n, r\n
        .endr
        e_lis       r4, __ram_start__@h
        e_or2i      r4, __ram_start__@l
        e_lis       r5, __ram_end__@h
        e_or2i      r5, __ram_end__@l
.cleareccloop:
        se_cmpl     r4, r5
        se_bge      .cleareccend
        e_stmw      r16, 0(r4)
        e_addi      r4, r4, 64
        se_b        .cleareccloop
.cleareccend:

        /*
         * Branch prediction enabled.
         */
        e_li        r3, BOOT_BUCSR_DEFAULT
        mtspr       1013, r3       /* BUCSR */

        /*
         * Cache invalidated and then enabled.
         */
        e_li        r3, 0
        se_isync
        mtspr       1011, r3       /* LICSR1 */
        e_li        r3, LICSR1_ICINV
        se_isync
        mtspr       1011, r3       /* LICSR1 */
        e_li        r4, LICSR1_ICINV
.inv:   mfspr       r3, 1011       /* LICSR1 */
        and         r3, r3, r4
        se_cmpi     r3, 0
        se_bne      .inv
        e_lis       r3, BOOT_LICSR1_DEFAULT@h
        e_or2i      r3, BOOT_LICSR1_DEFAULT@l
        se_isync
        mtspr       1011, r3       /* LICSR1 */
        se_isync

        mtlr        r12
        se_blr

        .align      2
.tlbtable:
        .long       TLB0_MAS0, TLB0_MAS1, TLB0_MAS2, TLB0_MAS3
        .long       TLB1_MAS0, TLB1_MAS1, TLB1_MAS2, TLB1_MAS3
        .long       TLB2_MAS0, TLB2_MAS1, TLB2_MAS2, TLB2_MAS3
        .long       TLB3_MAS0, TLB3_MAS1, TLB3_MAS2, TLB3_MAS3
        .long       TLB4_MAS0, TLB4_MAS1, TLB4_MAS2, TLB4_MAS3
        .long       TLB5_MAS0, TLB5_MAS1, TLB5_MAS2, TLB5_MAS3
.tlbtable_end:
#endif /* BOOT_PERFORM_CORE_INIT */

        /*
         * Exception vectors initialization.
         */
        .align      2
_ivinit:
        /* IVPR initialization.*/
        e_lis       r3, __ivpr_base__@h
        e_or2i      r3, __ivpr_base__@l
        mtspr       63, r3

        /* IVORs initialization.*/
        e_lis       r3, _unhandled_exception@h
        e_or2i      r3, _unhandled_exception@l

        mtspr       400, r3        /* IVOR0-15 */
        mtspr       401, r3
        mtspr       402, r3
        mtspr       403, r3
        mtspr       404, r3
        mtspr       405, r3
        mtspr       406, r3
        mtspr       407, r3
        mtspr       408, r3
        mtspr       409, r3
        mtspr       410, r3
        mtspr       411, r3
        mtspr       412, r3
        mtspr       413, r3
        mtspr       414, r3
        mtspr       415, r3
        mtspr       528, r3        /* IVOR32-34 */
        mtspr       529, r3
        mtspr       530, r3

        /* MSR initialization, after setting up the vectors.*/
        e_lis       r3, BOOT_MSR_DEFAULT@h
        e_or2i      r3, BOOT_MSR_DEFAULT@l
        mtmsr       r3
        se_isync

        se_blr

        .section    .handlers, "ax"

        /*
         * Unhandled exceptions handler, the vectors require a 16 bytes
         * alignment.
         */
        .align      4
        .weak       _unhandled_exception
        .type       _unhandled_exception, @function
_unhandled_exception:
        se_b        _unhandled_exception

#endif /* !defined(__DOXYGEN__) */

/** @} */
