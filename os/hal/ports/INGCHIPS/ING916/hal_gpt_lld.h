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
 * @file    ING916/hal_gpt_lld.h
 * @brief   ING916 GPT subsystem low level driver header.
 * @details GPTD1, GPTD2 and GPTD3 are the APB timers TMR0, TMR1 and TMR2,
 *          each on its channel 0 as one 32-bit down counter. The counter
 *          clock is one of:
 *          - the APB clock (SYSCTRL_GetPClk()),
 *          - the 24 MHz oscillator divided by 1 to 15 (the divider is shared
 *            by the three timers: all timers on this source must use the
 *            same frequency),
 *          - the real-time 32 kHz clock (ING916_GPT_FREQ_32K): nominally
 *            32768 Hz, but with the internal RC oscillator, as on the
 *            GMK68, the platform only calibrates it near that (about
 *            32.0 kHz measured), so intervals on it are approximate.
 *          The driver picks the source that gives the configured frequency
 *          exactly, the APB clock first.
 *
 * @addtogroup GPT
 * @{
 */

#ifndef HAL_GPT_LLD_H
#define HAL_GPT_LLD_H

#if (HAL_USE_GPT == TRUE) || defined(__DOXYGEN__)

/*===========================================================================*/
/* Driver constants.                                                         */
/*===========================================================================*/

/**
 * @brief   GPTConfig.frequency value selecting the real-time 32 kHz clock.
 * @details Intervals are in ticks of that clock, whatever its real rate.
 *          SYSCTRL_GetCLK32k() does not give it: it reads a divider the
 *          timers do not use.
 */
#define ING916_GPT_FREQ_32K                 32768U

/*===========================================================================*/
/* Driver pre-compile time settings.                                         */
/*===========================================================================*/

/**
 * @name    Configuration options
 * @{
 */
/**
 * @brief   GPTD1 (TMR0) enable switch.
 */
#if !defined(ING916_GPT_USE_TMR0) || defined(__DOXYGEN__)
#define ING916_GPT_USE_TMR0                 FALSE
#endif

/**
 * @brief   GPTD2 (TMR1) enable switch.
 */
#if !defined(ING916_GPT_USE_TMR1) || defined(__DOXYGEN__)
#define ING916_GPT_USE_TMR1                 FALSE
#endif

/**
 * @brief   GPTD3 (TMR2) enable switch.
 */
#if !defined(ING916_GPT_USE_TMR2) || defined(__DOXYGEN__)
#define ING916_GPT_USE_TMR2                 FALSE
#endif
/** @} */

/*===========================================================================*/
/* Derived constants and error checks.                                       */
/*===========================================================================*/

#if (ING916_GPT_USE_TMR0 == FALSE) && (ING916_GPT_USE_TMR1 == FALSE) &&     \
    (ING916_GPT_USE_TMR2 == FALSE)
#error "GPT driver activated but no TMR peripheral assigned"
#endif

/*===========================================================================*/
/* Driver data structures and types.                                         */
/*===========================================================================*/

/**
 * @brief   GPT frequency type.
 */
typedef uint32_t gptfreq_t;

/**
 * @brief   GPT counter type.
 */
typedef uint32_t gptcnt_t;

/**
 * @brief   Driver configuration structure.
 */
typedef struct {
  /**
   * @brief   Timer clock in Hz.
   * @note    It must be the APB clock, 24 MHz divided by 1 to 15, or
   *          ING916_GPT_FREQ_32K.
   */
  gptfreq_t                 frequency;
  /**
   * @brief   Timer callback pointer.
   * @note    This callback is invoked on GPT counter events.
   */
  gptcallback_t             callback;
  /* End of the mandatory fields.*/
} GPTConfig;

/**
 * @brief   Structure representing a GPT driver.
 */
struct GPTDriver {
  /**
   * @brief Driver state.
   */
  gptstate_t                state;
  /**
   * @brief Current configuration data.
   */
  const GPTConfig           *config;
#if defined(GPT_DRIVER_EXT_FIELDS)
  GPT_DRIVER_EXT_FIELDS
#endif
  /* End of the mandatory fields.*/
  /**
   * @brief Timer block.
   */
  TMR_TypeDef               *tmr;
  /**
   * @brief Timer index, 0 to 2.
   */
  uint8_t                   index;
  /**
   * @brief Shared divider of the 24 MHz source in use, 0 if not.
   */
  uint8_t                   osc_div;
};

/*===========================================================================*/
/* Driver macros.                                                            */
/*===========================================================================*/

/**
 * @brief   Changes the interval of GPT peripheral.
 * @details This function changes the interval of a running GPT unit.
 * @pre     The GPT unit must be running in continuous mode.
 * @post    The GPT unit interval is changed to the new value, from the next
 *          reload.
 *
 * @param[in] gptp      pointer to a @p GPTDriver object
 * @param[in] interval  new cycle time in timer ticks
 *
 * @notapi
 */
#define gpt_lld_change_interval(gptp, interval)                             \
  ((gptp)->tmr->Channels[0].Reload = (uint32_t)((interval) - 1U))

/**
 * @brief   Returns the interval of GPT peripheral.
 * @pre     The GPT unit must be running in continuous mode.
 *
 * @param[in] gptp      pointer to a @p GPTDriver object
 * @return              The current interval.
 *
 * @notapi
 */
#define gpt_lld_get_interval(gptp)                                          \
  ((gptcnt_t)((gptp)->tmr->Channels[0].Reload + 1U))

/**
 * @brief   Returns the counter value of GPT peripheral.
 * @pre     The GPT unit must be running in continuous mode.
 * @note    The nature of the counter is not defined, it may count upward
 *          or downward, it could be continuously running or not.
 *
 * @param[in] gptp      pointer to a @p GPTDriver object
 * @return              The current counter value, the ticks elapsed in the
 *                      current period.
 *
 * @notapi
 */
#define gpt_lld_get_counter(gptp)                                           \
  ((gptcnt_t)((gptp)->tmr->Channels[0].Reload -                             \
              (gptp)->tmr->Channels[0].Counter))

/*===========================================================================*/
/* External declarations.                                                    */
/*===========================================================================*/

#if (ING916_GPT_USE_TMR0 == TRUE) && !defined(__DOXYGEN__)
extern GPTDriver GPTD1;
#endif

#if (ING916_GPT_USE_TMR1 == TRUE) && !defined(__DOXYGEN__)
extern GPTDriver GPTD2;
#endif

#if (ING916_GPT_USE_TMR2 == TRUE) && !defined(__DOXYGEN__)
extern GPTDriver GPTD3;
#endif

#ifdef __cplusplus
extern "C" {
#endif
  void gpt_lld_init(void);
  void gpt_lld_start(GPTDriver *gptp);
  void gpt_lld_stop(GPTDriver *gptp);
  void gpt_lld_start_timer(GPTDriver *gptp, gptcnt_t interval);
  void gpt_lld_stop_timer(GPTDriver *gptp);
  void gpt_lld_polled_delay(GPTDriver *gptp, gptcnt_t interval);
#ifdef __cplusplus
}
#endif

#endif /* HAL_USE_GPT == TRUE */

#endif /* HAL_GPT_LLD_H */

/** @} */
