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
 * @file    ING916/hal_pwm_lld.h
 * @brief   ING916 PWM low level driver header.
 * @details PWMD1, PWMD2 and PWMD3 are the three channels of the PWM block,
 *          each with its own period and one ChibiOS channel: output A, and
 *          optionally its complement on output B. The counter clock is the
 *          24 MHz oscillator divided by 1 to 15, or the real-time 32 kHz
 *          clock (ING916_PWM_FREQ_32K); the block has one clock, so all
 *          running PWM drivers need the same frequency. The block has no
 *          period or compare interrupts: callbacks are not supported.
 *
 * @addtogroup PWM
 * @{
 */

#ifndef HAL_PWM_LLD_H
#define HAL_PWM_LLD_H

#if (HAL_USE_PWM == TRUE) || defined(__DOXYGEN__)

/*===========================================================================*/
/* Driver constants.                                                         */
/*===========================================================================*/

/**
 * @brief   Number of PWM channels per PWM driver.
 */
#define PWM_CHANNELS                        1U

/**
 * @brief   pwm_lld_start() returns a status: an unavailable frequency fails
 *          pwmStart().
 */
#define PWM_LLD_ENHANCED_API

/**
 * @brief   PWMConfig.frequency value selecting the real-time 32 kHz clock
 *          (nominal: about 32.0 kHz on the GMK68, see hal_gpt_lld.h).
 */
#define ING916_PWM_FREQ_32K                 32768U

/*===========================================================================*/
/* Driver pre-compile time settings.                                         */
/*===========================================================================*/

/**
 * @name    Configuration options
 * @{
 */
/**
 * @brief   PWMD1 (PWM channel 0) enable switch.
 */
#if !defined(ING916_PWM_USE_PWM0) || defined(__DOXYGEN__)
#define ING916_PWM_USE_PWM0                 FALSE
#endif

/**
 * @brief   PWMD2 (PWM channel 1) enable switch.
 */
#if !defined(ING916_PWM_USE_PWM1) || defined(__DOXYGEN__)
#define ING916_PWM_USE_PWM1                 FALSE
#endif

/**
 * @brief   PWMD3 (PWM channel 2) enable switch.
 */
#if !defined(ING916_PWM_USE_PWM2) || defined(__DOXYGEN__)
#define ING916_PWM_USE_PWM2                 FALSE
#endif
/** @} */

/*===========================================================================*/
/* Derived constants and error checks.                                       */
/*===========================================================================*/

#if (ING916_PWM_USE_PWM0 == FALSE) && (ING916_PWM_USE_PWM1 == FALSE) &&     \
    (ING916_PWM_USE_PWM2 == FALSE)
#error "PWM driver activated but no PWM channel assigned"
#endif

/*===========================================================================*/
/* Driver data structures and types.                                         */
/*===========================================================================*/

/**
 * @brief   Type of a PWM mode.
 */
typedef uint32_t pwmmode_t;

/**
 * @brief   Type of a PWM channel.
 */
typedef uint8_t pwmchannel_t;

/**
 * @brief   Type of a channels mask.
 */
typedef uint32_t pwmchnmsk_t;

/**
 * @brief   Type of a PWM counter.
 */
typedef uint32_t pwmcnt_t;

/**
 * @brief   Type of a PWM driver channel configuration structure.
 */
typedef struct {
  /**
   * @brief Channel active logic level.
   */
  pwmmode_t                 mode;
  /**
   * @brief Channel callback pointer: must be NULL.
   */
  pwmcallback_t             callback;
  /* End of the mandatory fields.*/
} PWMChannelConfig;

/**
 * @brief   Type of a PWM driver configuration structure.
 */
typedef struct {
  /**
   * @brief   Timer clock in Hz: 24 MHz divided by 1 to 15, or
   *          ING916_PWM_FREQ_32K.
   */
  uint32_t                  frequency;
  /**
   * @brief   PWM period in ticks.
   */
  pwmcnt_t                  period;
  /**
   * @brief   Periodic callback pointer: must be NULL.
   */
  pwmcallback_t             callback;
  /**
   * @brief   Channels configurations.
   */
  PWMChannelConfig          channels[PWM_CHANNELS];
  /* End of the mandatory fields.*/
  /**
   * @brief   Pad driven by output A, ING916_NO_PAD for none.
   */
  uint8_t                   pad_a;
  /**
   * @brief   Pad driven by output B (the complement of A), ING916_NO_PAD
   *          for none.
   */
  uint8_t                   pad_b;
} PWMConfig;

/**
 * @brief   Structure representing a PWM driver.
 */
struct PWMDriver {
  /**
   * @brief Driver state.
   */
  pwmstate_t                state;
  /**
   * @brief Current driver configuration data.
   */
  const PWMConfig           *config;
  /**
   * @brief   Current PWM period in ticks.
   */
  pwmcnt_t                  period;
  /**
   * @brief   Mask of the enabled channels.
   */
  pwmchnmsk_t               enabled;
  /**
   * @brief   Number of channels in this instance.
   */
  pwmchannel_t              channels;
#if defined(PWM_DRIVER_EXT_FIELDS)
  PWM_DRIVER_EXT_FIELDS
#endif
  /* End of the mandatory fields.*/
  /**
   * @brief   PWM channel index, 0 to 2.
   */
  uint8_t                   index;
  /**
   * @brief   Pads in use, for stop.
   */
  uint8_t                   pad_a;
  uint8_t                   pad_b;
};

/*===========================================================================*/
/* Driver macros.                                                            */
/*===========================================================================*/

/**
 * @brief   Changes the period the PWM peripheral.
 * @details This function changes the period of a PWM unit that has already
 *          been activated using @p pwmStart().
 * @pre     The PWM unit must have been activated using @p pwmStart().
 * @post    The PWM unit period is changed to the new value.
 * @note    The channel's width is not rescaled: enable it again after.
 *
 * @param[in] pwmp      pointer to a @p PWMDriver object
 * @param[in] period    new cycle time in ticks
 *
 * @notapi
 */
#define pwm_lld_change_period(pwmp, period)                                 \
  (APB_PWM->Channels[(pwmp)->index].PeraTh = (uint32_t)(period))

/*===========================================================================*/
/* External declarations.                                                    */
/*===========================================================================*/

#if (ING916_PWM_USE_PWM0 == TRUE) && !defined(__DOXYGEN__)
extern PWMDriver PWMD1;
#endif

#if (ING916_PWM_USE_PWM1 == TRUE) && !defined(__DOXYGEN__)
extern PWMDriver PWMD2;
#endif

#if (ING916_PWM_USE_PWM2 == TRUE) && !defined(__DOXYGEN__)
extern PWMDriver PWMD3;
#endif

#ifdef __cplusplus
extern "C" {
#endif
  void pwm_lld_init(void);
  msg_t pwm_lld_start(PWMDriver *pwmp);
  void pwm_lld_stop(PWMDriver *pwmp);
  void pwm_lld_enable_channel(PWMDriver *pwmp,
                              pwmchannel_t channel,
                              pwmcnt_t width);
  void pwm_lld_disable_channel(PWMDriver *pwmp, pwmchannel_t channel);
  void pwm_lld_enable_periodic_notification(PWMDriver *pwmp);
  void pwm_lld_disable_periodic_notification(PWMDriver *pwmp);
  void pwm_lld_enable_channel_notification(PWMDriver *pwmp,
                                           pwmchannel_t channel);
  void pwm_lld_disable_channel_notification(PWMDriver *pwmp,
                                            pwmchannel_t channel);
#ifdef __cplusplus
}
#endif

#endif /* HAL_USE_PWM == TRUE */

#endif /* HAL_PWM_LLD_H */

/** @} */
