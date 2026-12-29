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
 * @file    ING916/hal_wdg_lld.c
 * @brief   ING916 watchdog low level driver source.
 * @details The watchdog (ingsoc.h WDT_TypeDef) as the SDK's
 *          TMR_WatchDogEnable3() and friends drive it: every write needs the
 *          0x5AA5 key in WrEn first; Ctrl holds the reset stage length
 *          (bits 10:8), the interrupt stage length (bits 7:4), bit 0
 *          (enable), bit 2 (interrupt enable) and bit 3 (reset enable);
 *          writing 0xCAFE to Reset restarts it. The SDK also sets bit 28 of
 *          an always-on register (AON1 + 0x14) while it runs. It has its own
 *          clock gate, SYSCTRL_ITEM_APB_WDT (ingsoc's legacy
 *          SYSCTRL_ClkGate_APB_WDT alias, which names TMR0's gate, is
 *          wrong: with only TMR0's gate open the watchdog never counts).
 *
 * @addtogroup WDG
 * @{
 */

#include "hal.h"
#include "peripheral_sysctrl.h"

#if (HAL_USE_WDG == TRUE) || defined(__DOXYGEN__)

/*===========================================================================*/
/* Driver local definitions.                                                 */
/*===========================================================================*/

#define WDT_KEY                     0x5AA5U
#define WDT_RESTART                 0xCAFEU
#define WDT_CTRL_EN                 (1U << 0)
#define WDT_CTRL_RST_EN             (1U << 3)
#define AON1_BOOT                   (*(volatile uint32_t *)(AON1_CTRL_BASE + 0x14U))
#define AON1_BOOT_WDT               (1U << 28)

/*===========================================================================*/
/* Driver exported variables.                                                */
/*===========================================================================*/

#if (ING916_WDG_USE_WDT == TRUE) || defined(__DOXYGEN__)
WDGDriver WDGD1;
#endif

/*===========================================================================*/
/* Driver exported functions.                                                */
/*===========================================================================*/

/**
 * @brief   Low level WDG driver initialization.
 *
 * @notapi
 */
void wdg_lld_init(void) {

  WDGD1.state = WDG_STOP;
}

/**
 * @brief   Configures and activates the WDG peripheral.
 *
 * @param[in] wdgp      pointer to the @p WDGDriver object
 *
 * @notapi
 */
void wdg_lld_start(WDGDriver *wdgp) {
  const WDGConfig *cfg = wdgp->config;

  osalDbgCheck((cfg->stage1 <= ING916_WDG_STAGE1_65536S) &&
               (cfg->stage2 <= ING916_WDG_STAGE2_500MS));

  SYSCTRL_ClearClkGate(SYSCTRL_ITEM_APB_WDT);
  APB_WDT->WrEn = WDT_KEY;
  APB_WDT->Ctrl = ((uint32_t)cfg->stage2 << 8) | ((uint32_t)cfg->stage1 << 4) |
                  WDT_CTRL_RST_EN | WDT_CTRL_EN;
  AON1_BOOT |= AON1_BOOT_WDT;
  APB_WDT->WrEn = WDT_KEY;
  APB_WDT->Reset = WDT_RESTART;
}

/**
 * @brief   Deactivates the WDG peripheral.
 *
 * @param[in] wdgp      pointer to the @p WDGDriver object
 *
 * @notapi
 */
void wdg_lld_stop(WDGDriver *wdgp) {

  (void)wdgp;
  APB_WDT->WrEn = WDT_KEY;
  APB_WDT->Ctrl = 0U;
  AON1_BOOT &= ~AON1_BOOT_WDT;
  SYSCTRL_SetClkGate(SYSCTRL_ITEM_APB_WDT);
}

/**
 * @brief   Reloads WDG's counter.
 *
 * @param[in] wdgp      pointer to the @p WDGDriver object
 *
 * @notapi
 */
void wdg_lld_reset(WDGDriver * wdgp) {

  (void)wdgp;
  APB_WDT->WrEn = WDT_KEY;
  APB_WDT->Reset = WDT_RESTART;
}

#endif /* HAL_USE_WDG == TRUE */

/** @} */
