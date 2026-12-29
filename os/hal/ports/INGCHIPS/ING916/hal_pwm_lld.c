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
 * @file    ING916/hal_pwm_lld.c
 * @brief   ING916 PWM low level driver code.
 * @details Each channel runs in the SDK's "up without dead zone" mode:
 *          output A is high while the counter is at or above HighTh, B is
 *          its complement, and PeraTh sets the period. A disabled channel
 *          holds its outputs at the idle levels through the halt control.
 *          Active-low channels use HighTh = width instead of inverting the
 *          outputs, so the halt levels need no inversion either.
 *
 * @addtogroup PWM
 * @{
 */

#include "hal.h"

#if (HAL_USE_PWM == TRUE) || defined(__DOXYGEN__)

#include "peripheral_pinctrl.h"
#include "peripheral_pwm.h"

/*===========================================================================*/
/* Driver local definitions.                                                 */
/*===========================================================================*/

/* SYSCTRL CguCfg8: PWM clock on the 32 kHz clock (bit 15), its 24 MHz
   divider (bits 30:27) and the divider's update bit (31), as
   SYSCTRL_SelectPWMClk() writes them.*/
#define CGU8_PWM_32K                (1U << 15)
#define CGU8_PWM_DIV_POS            27U
#define CGU8_PWM_DIV_MASK           (0xFU << CGU8_PWM_DIV_POS)
#define CGU8_PWM_DIV_UPDATE         (1U << 31)

/*===========================================================================*/
/* Driver exported variables.                                                */
/*===========================================================================*/

#if (ING916_PWM_USE_PWM0 == TRUE) || defined(__DOXYGEN__)
PWMDriver PWMD1;
#endif

#if (ING916_PWM_USE_PWM1 == TRUE) || defined(__DOXYGEN__)
PWMDriver PWMD2;
#endif

#if (ING916_PWM_USE_PWM2 == TRUE) || defined(__DOXYGEN__)
PWMDriver PWMD3;
#endif

/*===========================================================================*/
/* Driver local variables and types.                                         */
/*===========================================================================*/

/* Started drivers (bit per channel) and the block clock they share.*/
static uint8_t users;
static uint32_t block_freq;

/*===========================================================================*/
/* Driver local functions.                                                   */
/*===========================================================================*/

/* Sets the block clock, or checks the running one. Called locked.*/
static bool set_clock(uint32_t f) {
  uint32_t slow, div;

  if (users != 0U) {
    return f == block_freq;
  }
  if (f == ING916_PWM_FREQ_32K) {
    APB_SYSCTRL->CguCfg8 |= CGU8_PWM_32K;
  }
  else {
    slow = SYSCTRL_GetSlowClk();
    if ((f == 0U) || ((slow % f) != 0U)) {
      return false;
    }
    div = slow / f;
    if ((div < 1U) || (div > 15U)) {
      return false;
    }
    APB_SYSCTRL->CguCfg8 = (APB_SYSCTRL->CguCfg8 &
                            ~(CGU8_PWM_32K | CGU8_PWM_DIV_MASK)) |
                           (div << CGU8_PWM_DIV_POS) | CGU8_PWM_DIV_UPDATE;
  }
  block_freq = f;
  return true;
}

/* Outputs held at the idle levels: A inactive, B its complement.*/
static void halt(PWMDriver *pwmp) {
  bool low = (pwmp->config->channels[0].mode & PWM_OUTPUT_MASK) ==
             PWM_OUTPUT_ACTIVE_LOW;

  PWM_HaltCtrlCfg(pwmp->index, low ? 1U : 0U, low ? 0U : 1U);
  PWM_HaltCtrlEnable(pwmp->index, 1U);
}

static void init_driver(PWMDriver *pwmp, unsigned index) {

  pwmObjectInit(pwmp);
  pwmp->channels = PWM_CHANNELS;
  pwmp->index = (uint8_t)index;
  pwmp->pad_a = ING916_NO_PAD;
  pwmp->pad_b = ING916_NO_PAD;
}

/*===========================================================================*/
/* Driver exported functions.                                                */
/*===========================================================================*/

/**
 * @brief   Low level PWM driver initialization.
 *
 * @notapi
 */
void pwm_lld_init(void) {

#if ING916_PWM_USE_PWM0 == TRUE
  init_driver(&PWMD1, 0U);
#endif
#if ING916_PWM_USE_PWM1 == TRUE
  init_driver(&PWMD2, 1U);
#endif
#if ING916_PWM_USE_PWM2 == TRUE
  init_driver(&PWMD3, 2U);
#endif
}

/**
 * @brief   Configures and activates the PWM peripheral.
 * @note    Starting a driver does not start its channel: it is enabled
 *          with pwmEnableChannel().
 *
 * @param[in] pwmp      pointer to a @p PWMDriver object
 * @return              The operation status.
 *
 * @notapi
 */
/* Everything a started channel holds; the HAL marks the driver stopped
   after a failed start without calling stop, so a failed start uses this
   too.*/
static void release(PWMDriver *pwmp) {
  uint8_t ch = pwmp->index;

  halt(pwmp);
  PWM_Enable(ch, 0U);
  if (pwmp->pad_a != ING916_NO_PAD) {
    (void)PINCTRL_SetPadMux(pwmp->pad_a, IO_SOURCE_GPIO);
  }
  if (pwmp->pad_b != ING916_NO_PAD) {
    (void)PINCTRL_SetPadMux(pwmp->pad_b, IO_SOURCE_GPIO);
  }
  pwmp->pad_a = ING916_NO_PAD;
  pwmp->pad_b = ING916_NO_PAD;
  users = (uint8_t)(users & ~(1U << ch));
  if (users == 0U) {
    SYSCTRL_SetClkGate(SYSCTRL_ITEM_APB_PWM);
  }
}

msg_t pwm_lld_start(PWMDriver *pwmp) {
  const PWMConfig *cfg = pwmp->config;
  uint8_t ch = pwmp->index;
  uint8_t saved = users;

  if ((cfg->callback != NULL) || (cfg->channels[0].callback != NULL) ||
      (cfg->period < 2U)) {
    if (pwmp->state == PWM_READY) {
      release(pwmp);
    }
    return HAL_RET_CONFIG_ERROR;
  }
  if (users == 0U) {
    SYSCTRL_ClearClkGate(SYSCTRL_ITEM_APB_PWM);
  }
  /* A restart may change the clock if no other channel runs.*/
  users = (uint8_t)(users & ~(1U << ch));
  if (!set_clock(cfg->frequency)) {
    users = saved;
    if (pwmp->state == PWM_READY) {
      release(pwmp);
    }
    else if (users == 0U) {
      SYSCTRL_SetClkGate(SYSCTRL_ITEM_APB_PWM);
    }
    return HAL_RET_CONFIG_ERROR;
  }
  users = (uint8_t)(users | (1U << ch));

  PWM_Enable(ch, 0U);
  PWM_SetMode(ch, PWM_WORK_MODE_UP_WITHOUT_DIED_ZONE);
  PWM_SetInvertOutput(ch, 0U, 0U);
  PWM_SetPeraThreshold(ch, cfg->period);
  PWM_SetHighThreshold(ch, 0U, cfg->period);
  halt(pwmp);
  PWM_SetMask(ch, 0U, 0U);
  PWM_Enable(ch, 1U);

  /* Pads.*/
  if (pwmp->pad_a != ING916_NO_PAD) {
    (void)PINCTRL_SetPadMux(pwmp->pad_a, IO_SOURCE_GPIO);
  }
  if (pwmp->pad_b != ING916_NO_PAD) {
    (void)PINCTRL_SetPadMux(pwmp->pad_b, IO_SOURCE_GPIO);
  }
  pwmp->pad_a = cfg->pad_a;
  pwmp->pad_b = cfg->pad_b;
  if (((cfg->pad_a != ING916_NO_PAD) &&
       (PINCTRL_SetPadMux(cfg->pad_a,
                          (io_source_t)(IO_SOURCE_PWM0_A + 2U * ch)) != 0)) ||
      ((cfg->pad_b != ING916_NO_PAD) &&
       (PINCTRL_SetPadMux(cfg->pad_b,
                          (io_source_t)(IO_SOURCE_PWM0_B + 2U * ch)) != 0))) {
    release(pwmp);
    return HAL_RET_CONFIG_ERROR;
  }
  return HAL_RET_SUCCESS;
}

/**
 * @brief   Deactivates the PWM peripheral.
 *
 * @param[in] pwmp      pointer to a @p PWMDriver object
 *
 * @notapi
 */
void pwm_lld_stop(PWMDriver *pwmp) {

  if (pwmp->state == PWM_READY) {
    release(pwmp);
  }
}

/**
 * @brief   Enables a PWM channel.
 * @pre     The PWM unit must have been activated using @p pwmStart().
 * @post    The channel is active using the specified configuration.
 * @note    A new width takes effect at once.
 *
 * @param[in] pwmp      pointer to a @p PWMDriver object
 * @param[in] channel   PWM channel identifier (0...channels-1)
 * @param[in] width     PWM pulse width as clock pulses number
 *
 * @notapi
 */
void pwm_lld_enable_channel(PWMDriver *pwmp,
                            pwmchannel_t channel,
                            pwmcnt_t width) {
  uint8_t ch = pwmp->index;
  bool low = (pwmp->config->channels[0].mode & PWM_OUTPUT_MASK) ==
             PWM_OUTPUT_ACTIVE_LOW;

  (void)channel;
  if (width > pwmp->period) {
    width = pwmp->period;
  }
  PWM_SetHighThreshold(ch, 0U, low ? width : pwmp->period - width);
  PWM_HaltCtrlEnable(ch, 0U);
}

/**
 * @brief   Disables a PWM channel and its notification.
 * @pre     The PWM unit must have been activated using @p pwmStart().
 * @post    The channel is disabled and its output line returned to the
 *          idle state.
 *
 * @param[in] pwmp      pointer to a @p PWMDriver object
 * @param[in] channel   PWM channel identifier (0...channels-1)
 *
 * @notapi
 */
void pwm_lld_disable_channel(PWMDriver *pwmp, pwmchannel_t channel) {

  (void)channel;
  halt(pwmp);
}

/**
 * @brief   Not supported: the PWM block has no period interrupt.
 *
 * @param[in] pwmp      pointer to a @p PWMDriver object
 *
 * @notapi
 */
void pwm_lld_enable_periodic_notification(PWMDriver *pwmp) {

  (void)pwmp;
  osalDbgAssert(false, "not supported");
}

/**
 * @brief   Not supported: the PWM block has no period interrupt.
 *
 * @param[in] pwmp      pointer to a @p PWMDriver object
 *
 * @notapi
 */
void pwm_lld_disable_periodic_notification(PWMDriver *pwmp) {

  (void)pwmp;
}

/**
 * @brief   Not supported: the PWM block has no compare interrupt.
 *
 * @param[in] pwmp      pointer to a @p PWMDriver object
 * @param[in] channel   PWM channel identifier (0...channels-1)
 *
 * @notapi
 */
void pwm_lld_enable_channel_notification(PWMDriver *pwmp,
                                         pwmchannel_t channel) {

  (void)pwmp;
  (void)channel;
  osalDbgAssert(false, "not supported");
}

/**
 * @brief   Not supported: the PWM block has no compare interrupt.
 *
 * @param[in] pwmp      pointer to a @p PWMDriver object
 * @param[in] channel   PWM channel identifier (0...channels-1)
 *
 * @notapi
 */
void pwm_lld_disable_channel_notification(PWMDriver *pwmp,
                                          pwmchannel_t channel) {

  (void)pwmp;
  (void)channel;
}

#endif /* HAL_USE_PWM == TRUE */

/** @} */
