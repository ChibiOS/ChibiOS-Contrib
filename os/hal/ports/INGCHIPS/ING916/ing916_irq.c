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
 * @file    ING916/ing916_irq.c
 * @brief   Interrupt routing through the INGCHIPS platform.
 *
 * @addtogroup HAL
 * @{
 */

#include "hal.h"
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

/**
 * @brief   Platform IRQs registered by the port, one bit per type.
 */
static uint64_t registered;

/**
 * @brief   NVIC number of the reschedule IRQ.
 */
static int reschedule_irqn = -1;

/*===========================================================================*/
/* Driver local functions.                                                   */
/*===========================================================================*/

/*===========================================================================*/
/* Driver interrupt handlers.                                                */
/*===========================================================================*/

/**
 * @brief   Reschedule request handler.
 * @details Does nothing itself: the epilogue switches to a thread made
 *          ready by code that could not run an epilogue.
 */
static ING916_IRQ_HANDLER(reschedule_isr) {

  (void)user_data;

  OSAL_IRQ_PROLOGUE();
  OSAL_IRQ_EPILOGUE();
  return 0U;
}

/*===========================================================================*/
/* Driver exported functions.                                                */
/*===========================================================================*/

/**
 * @brief   Interrupt routing initialization.
 *
 * @notapi
 */
void ing916IrqInit(void) {

  registered = 0U;
  reschedule_irqn = ing916IrqNumber(ING916_RESCHEDULE_IRQ);
  ing916IrqRegister(ING916_RESCHEDULE_IRQ, reschedule_isr, NULL);
}

/**
 * @brief   Registers a handler for a platform IRQ and enables it.
 * @note    The platform disables the IRQs it enabled when it wakes up from
 *          a sleep mode. Power management code must re-register them.
 *
 * @param[in] type      platform IRQ
 * @param[in] isr       handler, see @p ING916_IRQ_HANDLER
 * @param[in] user_data passed to the handler
 */
void ing916IrqRegister(platform_irq_callback_type_t type, ing916_isr_t isr,
                       void *user_data) {

  osalDbgCheck((unsigned)type < (unsigned)PLATFORM_CB_IRQ_MAX);

  registered |= (uint64_t)1U << (unsigned)type;
  platform_set_irq_callback(type, (f_platform_irq_cb)isr, user_data);
}

/**
 * @brief   Disables a platform IRQ registered by the port.
 *
 * @param[in] type      platform IRQ
 */
void ing916IrqUnregister(platform_irq_callback_type_t type) {

  osalDbgCheck((unsigned)type < (unsigned)PLATFORM_CB_IRQ_MAX);

  platform_enable_irq(type, 0U);
  registered &= ~((uint64_t)1U << (unsigned)type);
}

/**
 * @brief   NVIC IRQ number of a platform IRQ.
 *
 * @param[in] type      platform IRQ
 * @return              the IRQ number.
 */
int ing916IrqNumber(platform_irq_callback_type_t type) {

  return (int)platform_read_info((platform_info_item_t)
                                 (PLATFOFM_INFO_IRQ_NUMBER + (int)type));
}

/**
 * @brief   Disables, in the NVIC, every IRQ registered by the port and
 *          clears its pending state.
 * @note    Used before leaving the application.
 */
void ing916IrqDisableAll(void) {
  unsigned type;

  for (type = 0U; type < (unsigned)PLATFORM_CB_IRQ_MAX; type++) {
    if ((registered & ((uint64_t)1U << type)) != 0U) {
      int n = ing916IrqNumber((platform_irq_callback_type_t)type);
      if (n >= 0) {
        NVIC_DisableIRQ((IRQn_Type)n);
        NVIC_ClearPendingIRQ((IRQn_Type)n);
      }
    }
  }
  registered = 0U;
}

/**
 * @brief   Registered IRQs that are enabled in the NVIC, one bit per type.
 * @note    For power management: the platform disables IRQs when it wakes
 *          up from a sleep mode, see @p ing916IrqEnable().
 *
 * @return              the IRQs
 */
uint64_t ing916IrqGetEnabled(void) {
  uint64_t enabled = 0U;
  unsigned type;

  for (type = 0U; type < (unsigned)PLATFORM_CB_IRQ_MAX; type++) {
    if ((registered & ((uint64_t)1U << type)) != 0U) {
      int n = ing916IrqNumber((platform_irq_callback_type_t)type);
      if ((n >= 0) && (NVIC_GetEnableIRQ((IRQn_Type)n) != 0U)) {
        enabled |= (uint64_t)1U << type;
      }
    }
  }
  return enabled;
}

/**
 * @brief   Enables registered IRQs again.
 *
 * @param[in] types     IRQs, one bit per type, as returned by
 *                      @p ing916IrqGetEnabled()
 */
void ing916IrqEnable(uint64_t types) {
  unsigned type;

  types &= registered;
  for (type = 0U; type < (unsigned)PLATFORM_CB_IRQ_MAX; type++) {
    if ((types & ((uint64_t)1U << type)) != 0U) {
      platform_enable_irq((platform_irq_callback_type_t)type, 1U);
    }
  }
}

/**
 * @brief   Requests a reschedule at the end of the current interrupt.
 * @details For code running in an interrupt that is not a ChibiOS ISR,
 *          after an I-class call that may have made a thread ready.
 *          Outside interrupts it is not needed.
 *
 * @iclass
 */
void ing916RequestReschedule(void) {

  if (reschedule_irqn >= 0) {
    NVIC_SetPendingIRQ((IRQn_Type)reschedule_irqn);
  }
}

/** @} */
