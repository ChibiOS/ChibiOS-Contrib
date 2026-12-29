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
 * @file    ING916/hal_st_lld.h
 * @brief   ST Driver subsystem low level driver header.
 * @details SysTick in periodic mode, clocked by the 32768 Hz real time
 *          clock (SysTick external reference on ING916). The platform's
 *          SysTick handler calls ing916_st_tick_isr() through the gen_os
 *          driver.
 *
 * @addtogroup ST
 * @{
 */

#ifndef HAL_ST_LLD_H
#define HAL_ST_LLD_H

/*===========================================================================*/
/* Driver constants.                                                         */
/*===========================================================================*/

/*===========================================================================*/
/* Driver pre-compile time settings.                                         */
/*===========================================================================*/

/*===========================================================================*/
/* Derived constants and error checks.                                       */
/*===========================================================================*/

#if OSAL_ST_MODE == OSAL_ST_MODE_FREERUNNING
#error "ING916 ST driver: only OSAL_ST_MODE_PERIODIC is supported (CH_CFG_ST_TIMEDELTA == 0)"
#endif

#if (OSAL_ST_MODE == OSAL_ST_MODE_PERIODIC) &&                              \
    ((ING916_SYSTICK_REF_HZ % OSAL_ST_FREQUENCY) != 0)
#error "OSAL_ST_FREQUENCY must divide 32768 exactly (e.g. 1024)"
#endif

/*===========================================================================*/
/* Driver data structures and types.                                         */
/*===========================================================================*/

/*===========================================================================*/
/* Driver macros.                                                            */
/*===========================================================================*/

/*===========================================================================*/
/* External declarations.                                                    */
/*===========================================================================*/

#ifdef __cplusplus
extern "C" {
#endif
  void st_lld_init(void);
  void ing916_st_tick_isr(void);
#ifdef __cplusplus
}
#endif

/*===========================================================================*/
/* Driver inline functions.                                                  */
/*===========================================================================*/

#endif /* HAL_ST_LLD_H */

/** @} */
