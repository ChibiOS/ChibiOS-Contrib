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
 * @file    ING916/hal_wdg_lld.h
 * @brief   ING916 watchdog low level driver header.
 * @details The watchdog counts the real-time 32 kHz clock in two stages: an
 *          interrupt stage (interrupt unused here), then a reset stage at
 *          whose end the chip resets. wdgReset() restarts the first stage,
 *          so the chip resets when it isn't called for the two stages
 *          together. Each stage takes one of a few fixed lengths (the
 *          ING916_WDG_STAGE1_* and ING916_WDG_STAGE2_* values). The lengths
 *          are nominal, for 32768 Hz: with the internal RC oscillator, as
 *          on the GMK68 (about 32.0 kHz), they are about 2 % longer.
 *          SYSCTRL_GetCLK32k() does not give this clock (it reports 24000
 *          Hz there).
 *
 * @addtogroup WDG
 * @{
 */

#ifndef HAL_WDG_LLD_H
#define HAL_WDG_LLD_H

#if (HAL_USE_WDG == TRUE) || defined(__DOXYGEN__)

/*===========================================================================*/
/* Driver constants.                                                         */
/*===========================================================================*/

/**
 * @name    First stage lengths (SDK wdt_inttime_interval_t)
 * @{
 */
#define ING916_WDG_STAGE1_2MS               0U
#define ING916_WDG_STAGE1_8MS               1U
#define ING916_WDG_STAGE1_31MS              2U
#define ING916_WDG_STAGE1_62MS              3U
#define ING916_WDG_STAGE1_125MS             4U
#define ING916_WDG_STAGE1_250MS             5U
#define ING916_WDG_STAGE1_500MS             6U
#define ING916_WDG_STAGE1_1S                7U
#define ING916_WDG_STAGE1_4S                8U
#define ING916_WDG_STAGE1_16S               9U
#define ING916_WDG_STAGE1_64S               10U
#define ING916_WDG_STAGE1_256S              11U
#define ING916_WDG_STAGE1_1024S             12U
#define ING916_WDG_STAGE1_4096S             13U
#define ING916_WDG_STAGE1_16384S            14U
#define ING916_WDG_STAGE1_65536S            15U
/** @} */

/**
 * @name    Second stage lengths (SDK wdt_rsttime_interval_t)
 * @{
 */
#define ING916_WDG_STAGE2_4MS               0U
#define ING916_WDG_STAGE2_8MS               1U
#define ING916_WDG_STAGE2_16MS              2U
#define ING916_WDG_STAGE2_31MS              3U
#define ING916_WDG_STAGE2_62MS              4U
#define ING916_WDG_STAGE2_125MS             5U
#define ING916_WDG_STAGE2_250MS             6U
#define ING916_WDG_STAGE2_500MS             7U
/** @} */

/*===========================================================================*/
/* Driver pre-compile time settings.                                         */
/*===========================================================================*/

/**
 * @brief   WDGD1 enable switch.
 */
#if !defined(ING916_WDG_USE_WDT) || defined(__DOXYGEN__)
#define ING916_WDG_USE_WDT                  FALSE
#endif

/*===========================================================================*/
/* Derived constants and error checks.                                       */
/*===========================================================================*/

#if ING916_WDG_USE_WDT == FALSE
#error "WDG driver activated but no watchdog peripheral assigned"
#endif

/*===========================================================================*/
/* Driver data structures and types.                                         */
/*===========================================================================*/

/**
 * @brief   Type of a structure representing a WDG driver.
 */
typedef struct WDGDriver WDGDriver;

/**
 * @brief   Driver configuration structure.
 */
typedef struct {
  /**
   * @brief   First stage length, an ING916_WDG_STAGE1_* value.
   */
  uint8_t                   stage1;
  /**
   * @brief   Second stage length, an ING916_WDG_STAGE2_* value.
   */
  uint8_t                   stage2;
} WDGConfig;

/**
 * @brief   Structure representing a WDG driver.
 */
struct WDGDriver {
  /**
   * @brief   Driver state.
   */
  wdgstate_t                state;
  /**
   * @brief   Current configuration data.
   */
  const WDGConfig           *config;
  /* End of the mandatory fields.*/
};

/*===========================================================================*/
/* Driver macros.                                                            */
/*===========================================================================*/

/*===========================================================================*/
/* External declarations.                                                    */
/*===========================================================================*/

#if (ING916_WDG_USE_WDT == TRUE) && !defined(__DOXYGEN__)
extern WDGDriver WDGD1;
#endif

#ifdef __cplusplus
extern "C" {
#endif
  void wdg_lld_init(void);
  void wdg_lld_start(WDGDriver *wdgp);
  void wdg_lld_stop(WDGDriver *wdgp);
  void wdg_lld_reset(WDGDriver *wdgp);
#ifdef __cplusplus
}
#endif

#endif /* HAL_USE_WDG == TRUE */

#endif /* HAL_WDG_LLD_H */

/** @} */
