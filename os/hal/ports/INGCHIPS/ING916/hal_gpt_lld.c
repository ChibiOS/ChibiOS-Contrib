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
 * @file    ING916/hal_gpt_lld.c
 * @brief   ING916 GPT subsystem low level driver source.
 * @details The timer block (SDK peripheral_timer.h, ingsoc.h TMR_TypeDef)
 *          has two channels, each with a control register (bits 2:0 mode,
 *          bit 3 APB clock), a reload value and a down counter. A channel
 *          in 32-bit mode counts from the reload value down to zero, raises
 *          its timer 0 interrupt (bit 0 of the channel's four bits in IntEn
 *          and IntStatus) and reloads: one period is reload + 1 ticks.
 *          IntStatus bits are cleared by writing 1, and only set while the
 *          interrupt is enabled in IntEn.
 *
 * @addtogroup GPT
 * @{
 */

#include "hal.h"
#include "peripheral_sysctrl.h"

#if (HAL_USE_GPT == TRUE) || defined(__DOXYGEN__)

/*===========================================================================*/
/* Driver local definitions.                                                 */
/*===========================================================================*/

#define CH                          0U
#define CTRL_MODE_32BIT             1U
#define CTRL_CLK_APB                (1U << 3)
#define CH_TIMER0                   (1U << (CH * 4U))

/* SYSCTRL CguCfg[1] bit 15 + n: timer n on the 32 kHz clock.*/
#define CGU1_TMR_32K(n)             (1U << (15U + (n)))
/* SYSCTRL CguCfg8: the shared 24 MHz divider (bits 23:20) and its update
   bit (24), as SYSCTRL_SelectTimerClk() writes them.*/
#define CGU8_TMR_DIV_POS            20U
#define CGU8_TMR_DIV_MASK           (0xFU << CGU8_TMR_DIV_POS)
#define CGU8_TMR_DIV_UPDATE         (1U << 24)

/*===========================================================================*/
/* Driver exported variables.                                                */
/*===========================================================================*/

#if (ING916_GPT_USE_TMR0 == TRUE) || defined(__DOXYGEN__)
GPTDriver GPTD1;
#endif

#if (ING916_GPT_USE_TMR1 == TRUE) || defined(__DOXYGEN__)
GPTDriver GPTD2;
#endif

#if (ING916_GPT_USE_TMR2 == TRUE) || defined(__DOXYGEN__)
GPTDriver GPTD3;
#endif

/*===========================================================================*/
/* Driver local variables and types.                                         */
/*===========================================================================*/

static const struct {
  TMR_TypeDef                   *tmr;
  SYSCTRL_Item                  gate;
  platform_irq_callback_type_t  irq;
} timers[3] = {
  {APB_TMR0, SYSCTRL_ITEM_APB_TMR0, PLATFORM_CB_IRQ_TIMER0},
  {APB_TMR1, SYSCTRL_ITEM_APB_TMR1, PLATFORM_CB_IRQ_TIMER1},
  {APB_TMR2, SYSCTRL_ITEM_APB_TMR2, PLATFORM_CB_IRQ_TIMER2}
};

/* Users of the shared 24 MHz divider, a bit per timer.*/
static uint8_t osc_div_users;

/*===========================================================================*/
/* Driver local functions.                                                   */
/*===========================================================================*/

/* Picks the clock source for the configured frequency and sets the
   channel's control register. Returns false if no source gives it.*/
static bool set_clock(GPTDriver *gptp) {
  uint32_t f = gptp->config->frequency;
  uint32_t slow = SYSCTRL_GetSlowClk();
  uint32_t div;

  gptp->osc_div = 0U;
  if (f == SYSCTRL_GetPClk()) {
    gptp->tmr->Channels[CH].Ctrl = CTRL_MODE_32BIT | CTRL_CLK_APB;
    return true;
  }
  if (f == ING916_GPT_FREQ_32K) {
    APB_SYSCTRL->CguCfg[1] |= CGU1_TMR_32K(gptp->index);
    gptp->tmr->Channels[CH].Ctrl = CTRL_MODE_32BIT;
    return true;
  }
  if ((f == 0U) || ((slow % f) != 0U)) {
    return false;
  }
  div = slow / f;
  if ((div < 1U) || (div > 15U)) {
    return false;
  }
  /* gptStart() calls this with the system locked.*/
  if ((osc_div_users & (uint8_t)~(1U << gptp->index)) != 0U) {
    /* Another timer uses the divider: it must not change.*/
    if (((APB_SYSCTRL->CguCfg8 & CGU8_TMR_DIV_MASK) >> CGU8_TMR_DIV_POS) !=
        div) {
      return false;
    }
  }
  else {
    APB_SYSCTRL->CguCfg8 = (APB_SYSCTRL->CguCfg8 & ~CGU8_TMR_DIV_MASK) |
                           (div << CGU8_TMR_DIV_POS) | CGU8_TMR_DIV_UPDATE;
  }
  osc_div_users |= (uint8_t)(1U << gptp->index);
  APB_SYSCTRL->CguCfg[1] &= ~CGU1_TMR_32K(gptp->index);
  gptp->osc_div = (uint8_t)div;
  gptp->tmr->Channels[CH].Ctrl = CTRL_MODE_32BIT;
  return true;
}

static void serve_interrupt(GPTDriver *gptp) {
  TMR_TypeDef *tmr = gptp->tmr;

  if ((tmr->IntStatus & CH_TIMER0) == 0U) {
    return;
  }
  tmr->IntStatus = CH_TIMER0;
  _gpt_isr_invoke_cb(gptp);
}

/*===========================================================================*/
/* Driver interrupt handlers.                                                */
/*===========================================================================*/

static ING916_IRQ_HANDLER(gpt_isr) {
  OSAL_IRQ_PROLOGUE();
  serve_interrupt((GPTDriver *)user_data);
  OSAL_IRQ_EPILOGUE();
  return 0U;
}

/*===========================================================================*/
/* Driver exported functions.                                                */
/*===========================================================================*/

/**
 * @brief   Low level GPT driver initialization.
 *
 * @notapi
 */
void gpt_lld_init(void) {

#if ING916_GPT_USE_TMR0 == TRUE
  gptObjectInit(&GPTD1);
  GPTD1.tmr = APB_TMR0;
  GPTD1.index = 0U;
#endif
#if ING916_GPT_USE_TMR1 == TRUE
  gptObjectInit(&GPTD2);
  GPTD2.tmr = APB_TMR1;
  GPTD2.index = 1U;
#endif
#if ING916_GPT_USE_TMR2 == TRUE
  gptObjectInit(&GPTD3);
  GPTD3.tmr = APB_TMR2;
  GPTD3.index = 2U;
#endif
}

/**
 * @brief   Configures and activates the GPT peripheral.
 *
 * @param[in] gptp      pointer to the @p GPTDriver object
 *
 * @notapi
 */
void gpt_lld_start(GPTDriver *gptp) {
  TMR_TypeDef *tmr = gptp->tmr;

  if (gptp->state == GPT_STOP) {
    SYSCTRL_ClearClkGate(timers[gptp->index].gate);
    ing916IrqRegister(timers[gptp->index].irq, gpt_isr, gptp);
  }

  /* Channel stopped, its interrupt masked and cleared.*/
  tmr->ChEn &= ~(0xFU << (CH * 4U));
  tmr->IntEn &= ~(0xFU << (CH * 4U));
  tmr->IntStatus = 0xFU << (CH * 4U);

  if (!set_clock(gptp)) {
    osalDbgAssert(false, "invalid frequency");
  }
}

/**
 * @brief   Deactivates the GPT peripheral.
 *
 * @param[in] gptp      pointer to the @p GPTDriver object
 *
 * @notapi
 */
void gpt_lld_stop(GPTDriver *gptp) {
  TMR_TypeDef *tmr = gptp->tmr;

  if (gptp->state == GPT_READY) {
    tmr->ChEn &= ~(0xFU << (CH * 4U));
    tmr->IntEn &= ~(0xFU << (CH * 4U));
    tmr->IntStatus = 0xFU << (CH * 4U);
    ing916IrqUnregister(timers[gptp->index].irq);
    osc_div_users &= (uint8_t)~(1U << gptp->index);
    SYSCTRL_SetClkGate(timers[gptp->index].gate);
  }
}

/**
 * @brief   Starts the timer in continuous mode.
 *
 * @param[in] gptp      pointer to the @p GPTDriver object
 * @param[in] interval  period in ticks, at least 2
 *
 * @notapi
 */
void gpt_lld_start_timer(GPTDriver *gptp, gptcnt_t interval) {
  TMR_TypeDef *tmr = gptp->tmr;

  osalDbgCheck(interval >= 2U);

  tmr->ChEn &= ~(0xFU << (CH * 4U));
  tmr->Channels[CH].Reload = interval - 1U;
  tmr->IntStatus = CH_TIMER0;
  tmr->IntEn |= CH_TIMER0;
  /* Enabling loads the counter from the reload value.*/
  tmr->ChEn |= CH_TIMER0;
}

/**
 * @brief   Stops the timer.
 *
 * @param[in] gptp      pointer to the @p GPTDriver object
 *
 * @notapi
 */
void gpt_lld_stop_timer(GPTDriver *gptp) {
  TMR_TypeDef *tmr = gptp->tmr;

  tmr->ChEn &= ~CH_TIMER0;
  tmr->IntEn &= ~CH_TIMER0;
  tmr->IntStatus = CH_TIMER0;
}

/**
 * @brief   Starts the timer in one shot mode and waits for completion.
 * @details This function specifically polls the timer waiting for
 *          completion, the interrupt is not used.
 *
 * @param[in] gptp      pointer to the @p GPTDriver object
 * @param[in] interval  time interval in ticks, at least 2
 *
 * @notapi
 */
void gpt_lld_polled_delay(GPTDriver *gptp, gptcnt_t interval) {
  TMR_TypeDef *tmr = gptp->tmr;
  IRQn_Type irqn = (IRQn_Type)ing916IrqNumber(timers[gptp->index].irq);

  osalDbgCheck(interval >= 2U);

  /* The status bit only sets with the timer's interrupt enabled: masked
     at the NVIC instead.*/
  NVIC_DisableIRQ(irqn);
  tmr->ChEn &= ~(0xFU << (CH * 4U));
  tmr->Channels[CH].Reload = interval - 1U;
  tmr->IntStatus = CH_TIMER0;
  tmr->IntEn |= CH_TIMER0;
  tmr->ChEn |= CH_TIMER0;
  while ((tmr->IntStatus & CH_TIMER0) == 0U) {
  }
  tmr->ChEn &= ~CH_TIMER0;
  tmr->IntEn &= ~CH_TIMER0;
  tmr->IntStatus = CH_TIMER0;
  NVIC_ClearPendingIRQ(irqn);
  NVIC_EnableIRQ(irqn);
}

#endif /* HAL_USE_GPT == TRUE */

/** @} */
