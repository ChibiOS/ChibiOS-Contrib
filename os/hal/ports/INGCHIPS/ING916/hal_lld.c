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
 * @file    ING916/hal_lld.c
 * @brief   ING916 HAL subsystem low level driver source.
 *
 * Clocks are configured by the INGCHIPS platform before the app runs, so
 * hal_lld_init() only opens the clock gates of the peripherals the port
 * itself uses.
 *
 * @addtogroup HAL
 * @{
 */

#include "hal.h"
#include "peripheral_sysctrl.h"
#include "platform_api.h"

/*===========================================================================*/
/* Driver local definitions.                                                 */
/*===========================================================================*/

/*===========================================================================*/
/* Driver exported variables.                                                */
/*===========================================================================*/

/*===========================================================================*/
/* Driver local variables and types.                                         */
/*===========================================================================*/

/* Pin configuration as the platform left it, before the board or the
   application changed anything: restored before jumping to the vendor
   bootloader, which expects the pins as they come out of the platform.*/
static ing916_pins_t pins_at_start;

/*===========================================================================*/
/* Driver local functions.                                                   */
/*===========================================================================*/

/*===========================================================================*/
/* Driver interrupt handlers.                                                */
/*===========================================================================*/

/*===========================================================================*/
/* Driver exported functions.                                                */
/*===========================================================================*/

/**
 * @brief   Low level HAL driver initialization.
 *
 * @notapi
 */
void hal_lld_init(void) {

  /* GPIO and pin control clocks, needed by PAL.*/
  SYSCTRL_ClearClkGateMulti((1U << SYSCTRL_ITEM_APB_GPIO0) |
                            (1U << SYSCTRL_ITEM_APB_GPIO1) |
                            (1U << SYSCTRL_ITEM_APB_PinCtrl));
  ing916PinsSave(&pins_at_start);

  ing916IrqInit();

#if ING916_TUNE_RT_RC == TRUE
  /* Before the SysTick starts: it counts this clock.*/
  (void)platform_rt_rc_auto_tune();
#endif
}

/**
 * @brief   Current AHB (core) clock frequency in Hz.
 * @note    The platform may change it (PLATFORM_CFG_AUTO_REDUCE_CLOCK_FREQ),
 *          so it is read from the hardware each time.
 */
uint32_t ing916GetHClk(void) {

  return SYSCTRL_GetHClk();
}

static GIO_TypeDef *const gio[2] = {APB_GPIO0, APB_GPIO1};

/**
 * @brief   Saves the pin configuration.
 * @note    The SPI flash and bonding registers are not included.
 *
 * @param[out] p        the snapshot
 */
void ing916PinsSave(ing916_pins_t *p) {
  unsigned i;

  for (i = 0U; i < 7U; i++)  p->out[i] = APB_PINCTRL->OUT_CTRL[i];
  for (i = 0U; i < 11U; i++) p->in[i]  = APB_PINCTRL->IN_CTRL[i];
  for (i = 0U; i < 2U; i++) {
    p->pe[i]        = APB_PINCTRL->PE_CTRL[i];
    p->ps[i]        = APB_PINCTRL->PS_CTRL[i];
    p->is[i]        = APB_PINCTRL->IS_CTRL[i];
    p->dout[i]      = gio[i]->DataOut;
    p->dir[i]       = gio[i]->ChDir;
    p->ioie[i]      = gio[i]->IOIE;
    p->pull_en[i]   = gio[i]->PullEn;
    p->pull_type[i] = gio[i]->PullType;
    p->int_en[i]    = gio[i]->IntEn;
    p->int_mod[i][0] = gio[i]->IntMod[0];
    p->int_mod[i][1] = gio[i]->IntMod[1];
    p->int_mod[i][2] = gio[i]->IntMod[2];
    p->deb_en[i]    = gio[i]->DeBounceEn;
    p->deb_ctrl[i]  = gio[i]->DeBounceCtrl;
  }
  for (i = 0U; i < 3U; i++)  p->dr[i]  = APB_PINCTRL->DR_CTRL[i];
}

/**
 * @brief   Restores a pin configuration saved by @p ing916PinsSave().
 * @note    The GPIO and pin control clocks must be on.
 *
 * @param[in] p         the snapshot
 */
void ing916PinsRestore(const ing916_pins_t *p) {
  unsigned i;

  /* Directions first, so that no pin drives while its function changes.*/
  for (i = 0U; i < 2U; i++) {
    gio[i]->ChDir     = p->dir[i];
    gio[i]->DataOut   = p->dout[i];
    gio[i]->IOIE      = p->ioie[i];
    gio[i]->PullEn    = p->pull_en[i];
    gio[i]->PullType  = p->pull_type[i];
    gio[i]->DeBounceCtrl = p->deb_ctrl[i];
    gio[i]->DeBounceEn = p->deb_en[i];
    gio[i]->IntMod[0] = p->int_mod[i][0];
    gio[i]->IntMod[1] = p->int_mod[i][1];
    gio[i]->IntMod[2] = p->int_mod[i][2];
    gio[i]->IntEn     = p->int_en[i];
    APB_PINCTRL->PE_CTRL[i] = p->pe[i];
    APB_PINCTRL->PS_CTRL[i] = p->ps[i];
    APB_PINCTRL->IS_CTRL[i] = p->is[i];
  }
  for (i = 0U; i < 3U; i++)  APB_PINCTRL->DR_CTRL[i]  = p->dr[i];
  for (i = 0U; i < 11U; i++) APB_PINCTRL->IN_CTRL[i]  = p->in[i];
  for (i = 0U; i < 7U; i++)  APB_PINCTRL->OUT_CTRL[i] = p->out[i];
}

/**
 * @brief   Leaves the application and starts the vendor USB bootloader.
 * @details Same entry as the stock firmware's updater command 0xC0: load MSP
 *          from word 0 of the bootloader image and jump to word 1. Before
 *          that, everything ChibiOS set up that could fire into code that
 *          is no longer running is turned off:
 *          - the SysTick interrupt (left counting, as the SDK's no-OS
 *            driver does),
 *          - pending SysTick and PendSV requests,
 *          - every NVIC interrupt, enabled and pending: the ones registered
 *            through ing916IrqRegister() and the platform's own (timers,
 *            radio), which would otherwise fire into the bootloader's
 *            default handler. The stock firmware's jump disables IRQs 2-46
 *            one by one for the same reason; the bootloader enables the
 *            USB interrupt itself.
 *          - the pin configuration (mux, SWD input selection, pulls,
 *            directions), put back as it was when the HAL started.
 *          The core goes back to privileged thread mode on MSP with no FPU
 *          context, and interrupts are unmasked, as the stock firmware does
 *          when it jumps.
 */
void ing916JumpToBootloader(void) {
  const volatile uint32_t *bl = (const volatile uint32_t *)ING916_BOOTLOADER_BASE;
  uint32_t sp, entry;

  __disable_irq();

  SysTick->CTRL = SysTick_CTRL_ENABLE_Msk;          /* No TICKINT.*/
  SCB->ICSR = SCB_ICSR_PENDSTCLR_Msk | SCB_ICSR_PENDSVCLR_Msk;
  ing916IrqDisableAll();
  for (unsigned i = 0U; i < (sizeof NVIC->ICER / sizeof NVIC->ICER[0]); i++) {
    NVIC->ICER[i] = 0xFFFFFFFFU;
    NVIC->ICPR[i] = 0xFFFFFFFFU;
  }
  __DSB();
  __ISB();
  ing916PinsRestore(&pins_at_start);

  sp    = bl[0];
  entry = bl[1];

  /* From here on the stack must not be used: the switch to MSP, the new
     MSP value and the jump are done in one asm block.*/
  __asm volatile (
    "movs   r2, #0          \n"
    "msr    CONTROL, r2     \n"     /* MSP, privileged, no FPCA.*/
    "isb                    \n"
    "msr    MSP, %0         \n"
    "isb                    \n"
    "cpsie  i               \n"
    "bx     %1              \n"
    : : "r" (sp), "r" (entry) : "r2", "memory");

  while (true) {
  }
}

/** @} */
