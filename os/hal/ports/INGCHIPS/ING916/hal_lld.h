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
 * @file    ING916/hal_lld.h
 * @brief   ING916 HAL subsystem low level driver header.
 *
 * @addtogroup HAL
 * @{
 */

#ifndef HAL_LLD_H
#define HAL_LLD_H

#include "ing916_registry.h"
#include "ing916_irq.h"

/*===========================================================================*/
/* Driver constants.                                                         */
/*===========================================================================*/

/**
 * @brief   Platform name.
 */
#define PLATFORM_NAME           "ING916"

/**
 * @brief   The SPI driver implements the version 2 SPI API.
 */
#define HAL_LLD_SELECT_SPI_V2   TRUE

/*===========================================================================*/
/* Driver pre-compile time settings.                                         */
/*===========================================================================*/

/**
 * @brief   Tunes the internal real-time RC clock at start-up.
 * @details The SysTick counts the real-time clock (ING916_SYSTICK_REF_HZ,
 *          32768 Hz), which the platform takes by default from an internal
 *          RC oscillator. Untuned, the GMK68's ran about 10.6% fast, and the
 *          system time with it. hal_lld_init() tunes it to 32768 Hz with the
 *          platform's platform_rt_rc_auto_tune() (about 250 ms). Set it to
 *          FALSE on a board whose real-time clock is a 32768 Hz crystal.
 */
#if !defined(ING916_TUNE_RT_RC) || defined(__DOXYGEN__)
#define ING916_TUNE_RT_RC                   TRUE
#endif

/*===========================================================================*/
/* Derived constants and error checks.                                       */
/*===========================================================================*/

#if !defined(ING916_MCUCONF)
#error "Using a wrong mcuconf.h file, ING916_MCUCONF not defined"
#endif

/*===========================================================================*/
/* Driver data structures and types.                                         */
/*===========================================================================*/

/**
 * @brief   Snapshot of the pin configuration: pin control (function, input
 *          selection, pulls, drive) and both GPIO blocks, their interrupt
 *          and debounce settings included.
 */
typedef struct {
  uint32_t out[7], in[11], pe[2], ps[2], is[2], dr[3];
  uint32_t dout[2], dir[2], ioie[2], pull_en[2], pull_type[2];
  uint32_t int_en[2], int_mod[2][3], deb_en[2], deb_ctrl[2];
} ing916_pins_t;

/*===========================================================================*/
/* Driver macros.                                                            */
/*===========================================================================*/

/**
 * @name    Clock points
 * @{
 */
#define CLK_HCLK                0U      /**< AHB (core) clock.*/
#define CLK_ARRAY_SIZE          1U
/** @} */

/**
 * @brief   Returns the frequency of a clock point in Hz.
 */
#define hal_lld_get_clock_point(clkpt)                                      \
  ((clkpt) == CLK_HCLK ? ing916GetHClk() : 0U)

/*===========================================================================*/
/* External declarations.                                                    */
/*===========================================================================*/

#ifdef __cplusplus
extern "C" {
#endif
  void hal_lld_init(void);
  uint32_t ing916GetHClk(void);
  void ing916JumpToBootloader(void);
  void ing916PinsSave(ing916_pins_t *p);
  void ing916PinsRestore(const ing916_pins_t *p);
#ifdef __cplusplus
}
#endif

#endif /* HAL_LLD_H */

/** @} */
