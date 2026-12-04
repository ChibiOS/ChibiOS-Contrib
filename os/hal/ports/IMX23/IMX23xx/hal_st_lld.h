/*
    ChibiOS - Copyright (C) 2006-2026 Xael South.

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
 * @file    IMX23/IMX23xx/hal_st_lld.h
 * @brief   i.MX23 ST subsystem low level driver header.
 *
 * @details In periodic mode TIMROT timer 0 drives the kernel tick.
 *          In free-running mode timer 0 is a 16-bit counter extended by a
 *          wrap interrupt and timer 1 is the one-shot alarm.
 *
 * @addtogroup IMX23
 * @{
 */

#ifndef HAL_ST_LLD_H
#define HAL_ST_LLD_H

#include "imx23.h"

/*===========================================================================*/
/* Driver constants.                                                         */
/*===========================================================================*/

/* Use the 32 kHz timer clock, a multiple of 1000 for the lwIP bindings. */
#define IMX23_ST_PRESCALE       IMX23_TIMCTRL_PRESCALE_DIV_BY_1
#define IMX23_ST_SELECT         IMX23_TIMCTRL_SELECT_32KHZ_XTAL

/* TIMROT input clock frequency. */
#define IMX23_ST_FREQ           IMX23_TIMROT_TICK_HZ

#if OSAL_ST_MODE == OSAL_ST_MODE_PERIODIC
#if (OSAL_ST_FREQUENCY == 0) || (IMX23_ST_FREQ % OSAL_ST_FREQUENCY != 0) || \
    (IMX23_ST_FREQ / OSAL_ST_FREQUENCY < 2) || \
    (IMX23_ST_FREQ / OSAL_ST_FREQUENCY > 65536)
#error "Periodic system tick must divide the 32 kHz TIMROT clock"
#endif
#elif OSAL_ST_MODE == OSAL_ST_MODE_FREERUNNING
#if OSAL_ST_FREQUENCY != IMX23_ST_FREQ
#error "Free-running system timer must use the 32 kHz TIMROT clock"
#endif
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
  systime_t st_lld_get_counter(void);
  void st_lld_start_alarm(systime_t time);
  void st_lld_stop_alarm(void);
  void st_lld_set_alarm(systime_t time);
  systime_t st_lld_get_alarm(void);
  bool st_lld_is_alarm_active(void);
#ifdef __cplusplus
}
#endif

#endif /* HAL_ST_LLD_H */

/** @} */
