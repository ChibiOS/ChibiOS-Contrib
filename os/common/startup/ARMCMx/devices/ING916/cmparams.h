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
 * @file    ING916/cmparams.h
 * @brief   ARM Cortex-M4 parameters for the INGCHIPS ING916 family.
 */

#ifndef CMPARAMS_H
#define CMPARAMS_H

#define CORTEX_MODEL            4
#define CORTEX_HAS_FPU          1
#define CORTEX_PRIORITY_BITS    5U
#define CORTEX_MPU_REGIONS      8

/* The vector table belongs to the INGCHIPS platform binary (at 0x02002000),
   not to ChibiOS, so this number is only used for sanity checks.*/
#define CORTEX_NUM_VECTORS      64

/* The interrupt table is not ours, see ing916_irq.h. Interrupts are
   delivered through platform callbacks and the platform's own handlers
   for SysTick, SVCall and PendSV call into the gen_os driver.*/

#if !defined(_FROM_ASM_)
#include "ingsoc.h"

#if CORTEX_MODEL != __CORTEX_M
#error "CMSIS __CORTEX_M mismatch"
#endif

#if CORTEX_HAS_FPU != __FPU_PRESENT
#error "CMSIS __FPU_PRESENT mismatch"
#endif

#if CORTEX_PRIORITY_BITS != __NVIC_PRIO_BITS
#error "CMSIS __NVIC_PRIO_BITS mismatch"
#endif

#endif /* !defined(_FROM_ASM_) */

#endif /* CMPARAMS_H */
