/*
    Copyright (C) 2020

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
 * @file    hal_pal_lld.c
 * @brief   ES32 PAL subsystem low level driver source.
 *
 * @addtogroup PAL
 * @{
 */

#include "hal.h"

#if (HAL_USE_PAL == TRUE) || defined(__DOXYGEN__)

/*===========================================================================*/
/* Driver local definitions.                                                 */
/*===========================================================================*/

/*===========================================================================*/
/* Driver exported variables.                                                */
/*===========================================================================*/

#if (PAL_USE_WAIT == TRUE) || (PAL_USE_CALLBACKS == TRUE) || defined(__DOXYGEN__)
/**
 * @brief   Event records for the 16 GPIO EXTI channels.
 */
palevent_t _pal_events[16];
#endif

/*===========================================================================*/
/* Driver local variables and types.                                         */
/*===========================================================================*/

/*===========================================================================*/
/* Driver local functions.                                                   */
/*===========================================================================*/

#if PAL_USE_CALLBACKS || PAL_USE_WAIT || defined(__DOXYGEN__)
/**
 * @brief   Serves the pending events of a group of pads.
 */
static void pal_lld_serve_exti(uint32_t mask) {
  uint32_t flags = EXTI->IFM & mask;

  EXTI->ICR = flags;
  for (uint32_t pad = 0U; flags != 0U; pad++, flags >>= 1U) {
    if ((flags & 1U) != 0U) {
      _pal_isr_code(pad);
    }
  }
}
#endif

/*===========================================================================*/
/* Driver interrupt handlers.                                                */
/*===========================================================================*/

#if PAL_USE_CALLBACKS || PAL_USE_WAIT || defined(__DOXYGEN__)
/* EXTI 0-1, 2-3 and 4-15.*/
OSAL_IRQ_HANDLER(Vector54) {
  OSAL_IRQ_PROLOGUE();
  pal_lld_serve_exti(0x0003U);
  OSAL_IRQ_EPILOGUE();
}

OSAL_IRQ_HANDLER(Vector58) {
  OSAL_IRQ_PROLOGUE();
  pal_lld_serve_exti(0x000CU);
  OSAL_IRQ_EPILOGUE();
}

OSAL_IRQ_HANDLER(Vector5C) {
  OSAL_IRQ_PROLOGUE();
  pal_lld_serve_exti(0xFFF0U);
  OSAL_IRQ_EPILOGUE();
}
#endif

/*===========================================================================*/
/* Driver exported functions.                                                */
/*===========================================================================*/

/**
 * @brief   PAL driver initialization.
 *
 * @notapi
 */
void _pal_lld_init(void) {

#if PAL_USE_CALLBACKS || PAL_USE_WAIT || defined(__DOXYGEN__)
  unsigned i;

  for (i = 0; i < 16; i++) {
    _pal_init_event(i);
  }

  nvicEnableVector(EXTI_0to1_IRQn, ES32_PAL_EXTI_IRQ_PRIORITY);
  nvicEnableVector(EXTI_2to3_IRQn, ES32_PAL_EXTI_IRQ_PRIORITY);
  nvicEnableVector(EXTI_4to15_IRQn, ES32_PAL_EXTI_IRQ_PRIORITY);
#endif
}

/**
 * @brief   Pads mode setup.
 * @details This function programs a pads group belonging to the same port
 *          with the specified mode.
 * @note    @p PAL_MODE_UNCONNECTED is implemented as push pull at minimum
 *          speed.
 *
 * @param[in] port      the port identifier
 * @param[in] mask      the group mask
 * @param[in] mode      the mode
 *
 * @notapi
 */
void _pal_lld_setgroupmode(ioportid_t port,
                           ioportmask_t mask,
                           iomode_t mode)
{

  uint32_t mod   = (mode & PAL_ES32_MODE_MASK) >> 0;
  uint32_t ot  = (mode & PAL_ES32_OT_MASK) >> 2;
  uint32_t ds = (mode & PAL_ES32_DS_MASK) >> 3;
  uint32_t pud   = (mode & PAL_ES32_PUD_MASK) >> 5;
  uint32_t altr    = (mode & PAL_ES32_ALTERNATE_MASK) >> 7;
  uint32_t bit     = 0;
  while (true) {
    if ((mask & 1) != 0) {
      uint32_t altrmask, m1, m2, m4;

      altrmask = altr << ((bit & 7) * 4);
      m1 = 1 << bit;
      m2 = 3 << (bit * 2);
      m4 = 15 << ((bit & 7) * 4);
      port->OT  = (port->OT & ~m1) | ot;
      port->DS = (port->DS & ~m1) | ds;
      port->PUD   = (port->PUD & ~m2) | pud;
      if ((mode & PAL_ES32_MODE_MASK) == PAL_ES32_MODE_ALTERNATE) {
        /* If going in alternate mode then the alternate number is set
           before switching mode in order to avoid glitches.*/
        if (bit < 8)
          port->AFL = (port->AFL & ~m4) | altrmask;
        else
          port->AFH = (port->AFH & ~m4) | altrmask;
        port->MOD   = (port->MOD & ~m2) | mod;
      }
      else {
        /* If going into a non-alternate mode then the mode is switched
           before setting the alternate mode in order to avoid glitches.*/
        port->MOD   = (port->MOD & ~m2) | mod;
        if (bit < 8)
          port->AFL = (port->AFL & ~m4) | altrmask;
        else
          port->AFH = (port->AFH & ~m4) | altrmask;
      }
    }
    mask >>= 1;
    if (!mask)
      return;
    ot <<= 1;
    ds <<= 1;
    pud <<= 2;
    mod <<= 2;
    bit++;
  }
}

#if PAL_USE_CALLBACKS || PAL_USE_WAIT || defined(__DOXYGEN__)
/**
 * @brief   Pad event enable.
 * @note    Programming an unknown or unsupported mode is silently ignored.
 *
 * @param[in] port      port identifier
 * @param[in] pad       pad number within the port
 * @param[in] mode      pad event mode
 *
 * @notapi
 */
void _pal_lld_enablepadevent(ioportid_t port,
                             iopadid_t pad,
                             ioeventmode_t mode) {
  uint32_t padmask = 1U << pad;
  uint32_t shift = (pad & 7U) * 4U;
  uint32_t portidx = ((uint32_t)port - (uint32_t)GPIOA) >> 10U;
  volatile uint32_t *icfg = (pad < 8U) ? &EXTI->ICFG1 : &EXTI->ICFG2;

  EXTI->IDR = padmask;

  /* Port selection.*/
  *icfg = (*icfg & ~(15U << shift)) | (portidx << shift);

  /* Programming edge registers.*/
  if (mode & PAL_EVENT_MODE_RISING_EDGE)
    EXTI->RTS |= padmask;
  else
    EXTI->RTS &= ~padmask;
  if (mode & PAL_EVENT_MODE_FALLING_EDGE)
    EXTI->FTS |= padmask;
  else
    EXTI->FTS &= ~padmask;

  EXTI->ICR = padmask;
  EXTI->IER = padmask;
}

/**
 * @brief   Pad event disable.
 * @details This function disables previously programmed event callbacks.
 *
 * @param[in] port      port identifier
 * @param[in] pad       pad number within the port
 *
 * @notapi
 */
void _pal_lld_disablepadevent(ioportid_t port, iopadid_t pad) {
  uint32_t padmask = 1U << pad;

  (void)port;

  EXTI->IDR  = padmask;
  EXTI->RTS &= ~padmask;
  EXTI->FTS &= ~padmask;
  EXTI->ICR  = padmask;

  /* Callback cleared and/or thread reset.*/
  _pal_clear_event(pad);
}
#endif /* PAL_USE_CALLBACKS || PAL_USE_WAIT */
#endif /* HAL_USE_PAL == TRUE */

/** @} */
