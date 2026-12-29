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
 * @file    ING916/hal_st_lld.c
 * @brief   ST Driver subsystem low level driver code.
 *
 * @addtogroup ST
 * @{
 */

#include "hal.h"

#if (OSAL_ST_MODE != OSAL_ST_MODE_NONE) || defined(__DOXYGEN__)

/*===========================================================================*/
/* Driver local definitions.                                                 */
/*===========================================================================*/

#define ST_RELOAD       ((ING916_SYSTICK_REF_HZ / OSAL_ST_FREQUENCY) - 1U)

/*===========================================================================*/
/* Driver exported variables.                                                */
/*===========================================================================*/

/*===========================================================================*/
/* Driver local types.                                                       */
/*===========================================================================*/

/*===========================================================================*/
/* Driver local variables and types.                                         */
/*===========================================================================*/

/*===========================================================================*/
/* Driver local functions.                                                   */
/*===========================================================================*/

/*===========================================================================*/
/* Driver interrupt handlers.                                                */
/*===========================================================================*/

/**
 * @brief   System tick handler, called by the platform's SysTick handler
 *          through gen_os_driver_t.tick_isr.
 */
void ing916_st_tick_isr(void) {

  OSAL_IRQ_PROLOGUE();

  osalSysLockFromISR();
  osalOsTimerHandlerI();
  osalSysUnlockFromISR();

  OSAL_IRQ_EPILOGUE();
}

/*===========================================================================*/
/* Driver exported functions.                                                */
/*===========================================================================*/

/**
 * @brief   Low level ST driver initialization.
 * @note    Called from halInit(), which runs from main(), after the platform
 *          has received the gen_os driver: the platform's SysTick handler
 *          can safely call tick_isr from here on.
 *
 * @notapi
 */
void st_lld_init(void) {

  SysTick->CTRL = 0U;
  SysTick->LOAD = ST_RELOAD;
  SysTick->VAL  = 0U;
  /* CLKSOURCE = 0: external reference (32768 Hz).*/
  SysTick->CTRL = SysTick_CTRL_ENABLE_Msk | SysTick_CTRL_TICKINT_Msk;
}

#endif /* OSAL_ST_MODE != OSAL_ST_MODE_NONE */

/** @} */
