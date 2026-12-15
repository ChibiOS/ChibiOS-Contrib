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
 * @file    ING916/ing916_irq.h
 * @brief   Interrupt routing through the INGCHIPS platform.
 *
 * The vector table belongs to the platform binary. Peripheral interrupts
 * reach the app as callbacks registered with platform_set_irq_callback(),
 * which the platform calls from its own exception handlers.
 *
 * ChibiOS ISRs work in that position because the ARMv7-M port's IRQ
 * epilogue (ChibiOS RT 7.0) decides whether to reschedule from
 * SCB->ICSR.RETTOBASE and works on PSP only: it does not need to be the
 * function the hardware entered, as long as the platform's handler does
 * not touch PSP, which it has no reason to.
 *
 * Interrupt handlers for platform IRQs are written as:
 * @code
 *   ING916_IRQ_HANDLER(my_isr) {
 *     OSAL_IRQ_PROLOGUE();
 *     ...
 *     OSAL_IRQ_EPILOGUE();
 *     return 0U;
 *   }
 * @endcode
 * and registered with ing916IrqRegister(PLATFORM_CB_IRQ_xxx, my_isr).
 *
 * @addtogroup HAL
 * @{
 */

#ifndef ING916_IRQ_H
#define ING916_IRQ_H

/*===========================================================================*/
/* Driver constants.                                                         */
/*===========================================================================*/

/*===========================================================================*/
/* Driver pre-compile time settings.                                         */
/*===========================================================================*/

/**
 * @brief   Platform IRQ used to request a reschedule.
 * @details Code that is not a ChibiOS ISR (the platform's own handlers,
 *          through the gen_os driver) cannot run the ChibiOS IRQ epilogue.
 *          When it wakes a thread, it pends this IRQ, whose handler is just
 *          a prologue and an epilogue. Pick an IRQ whose peripheral the
 *          board does not use.
 */
#if !defined(ING916_RESCHEDULE_IRQ) || defined(__DOXYGEN__)
#define ING916_RESCHEDULE_IRQ               PLATFORM_CB_IRQ_PDM
#endif

/*===========================================================================*/
/* Derived constants and error checks.                                       */
/*===========================================================================*/

/*===========================================================================*/
/* Driver data structures and types.                                         */
/*===========================================================================*/

/**
 * @brief   Type of an interrupt handler called by the platform.
 */
typedef uint32_t (*ing916_isr_t)(void *user_data);

/*===========================================================================*/
/* Driver macros.                                                            */
/*===========================================================================*/

/**
 * @brief   Declares an interrupt handler for a platform IRQ.
 */
#define ING916_IRQ_HANDLER(name)    uint32_t name(void *user_data)

/*===========================================================================*/
/* External declarations.                                                    */
/*===========================================================================*/

#ifdef __cplusplus
extern "C" {
#endif
  void ing916IrqInit(void);
  void ing916IrqRegister(platform_irq_callback_type_t type, ing916_isr_t isr,
                         void *user_data);
  void ing916IrqUnregister(platform_irq_callback_type_t type);
  int ing916IrqNumber(platform_irq_callback_type_t type);
  void ing916IrqDisableAll(void);
  uint64_t ing916IrqGetEnabled(void);
  void ing916IrqEnable(uint64_t types);
  void ing916RequestReschedule(void);
#ifdef __cplusplus
}
#endif

#endif /* ING916_IRQ_H */

/** @} */
