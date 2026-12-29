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
 * @file    ING916/hal_pal_lld.c
 * @brief   ING916 PAL low level driver code.
 *
 * @addtogroup PAL
 * @{
 */

#include "hal.h"
#include "peripheral_pinctrl.h"

#if (HAL_USE_PAL == TRUE) || defined(__DOXYGEN__)

/*===========================================================================*/
/* Driver local definitions.                                                 */
/*===========================================================================*/

/*===========================================================================*/
/* Driver exported variables.                                                */
/*===========================================================================*/

/*===========================================================================*/
/* Driver local variables and types.                                         */
/*===========================================================================*/

/*===========================================================================*/
/* Driver local functions.                                                   */
/*===========================================================================*/

static inline void masked_write(volatile uint32_t *reg, uint32_t mask,
                                bool set) {

  if (set) {
    *reg |= mask;
  }
  else {
    *reg &= ~mask;
  }
}

static void set_pad_mode(ioportid_t port, uint32_t pad, iomode_t mode) {
  uint8_t chip_pad = (uint8_t)(pad + ((port == IOPORT2) ? ING916_GPIO1_FIRST_PAD : 0U));
  uint32_t bit = 1U << pad;
  pinctrl_pull_mode_t pull = PINCTRL_PULL_DISABLE;
  bool output = false;
  bool input_enable = true;

  switch (mode & PAL_ING916_MODE_MASK) {
  case PAL_MODE_RESET:
  case PAL_MODE_INPUT:
    break;
  case PAL_MODE_UNCONNECTED:
  case PAL_MODE_INPUT_PULLDOWN:
    pull = PINCTRL_PULL_DOWN;
    break;
  case PAL_MODE_INPUT_PULLUP:
    pull = PINCTRL_PULL_UP;
    break;
  case PAL_MODE_INPUT_ANALOG:
    input_enable = false;
    break;
  case PAL_MODE_OUTPUT_PUSHPULL:
    output = true;
    input_enable = false;
    break;
  case PAL_MODE_OUTPUT_OPENDRAIN:
  default:
    /* The ING916 pads have no open-drain output. Emulating it would need
       the pad to switch direction on every write, which PAL cannot express
       through palSetPad()/palClearPad().*/
    osalDbgAssert(false, "unsupported pad mode");
    output = true;
    input_enable = false;
    break;
  }

  (void)PINCTRL_SetPadMux(chip_pad, IO_SOURCE_GPIO);
  (void)PINCTRL_Pull(chip_pad, pull);
  if ((mode & PAL_ING916_DRIVE_SET) != 0U) {
    PINCTRL_SetDriveStrength(chip_pad, (pinctrl_drive_strength_t)
                             ((mode & PAL_ING916_DRIVE_MASK) >> PAL_ING916_DRIVE_SHIFT));
  }

  /* Same register usage as the SDK's GIO_SetDirection(): ChDir selects
     output, IOIE enables the input buffer.*/
  masked_write(&port->ChDir, bit, output);
  masked_write(&port->IOIE, bit, input_enable);
}

/*===========================================================================*/
/* Driver interrupt handlers.                                                */
/*===========================================================================*/

/*===========================================================================*/
/* Driver exported functions.                                                */
/*===========================================================================*/

/**
 * @brief   PAL driver initialization.
 * @note    Pads are configured by the board (boardInit()).
 *
 * @notapi
 */
void _pal_lld_init(void) {

}

/**
 * @brief   Pads mode setup.
 * @details Applies @p mode to every pad of @p port selected by @p mask.
 *
 * @param[in] port      the port identifier
 * @param[in] mask      the group mask
 * @param[in] mode      the mode
 *
 * @notapi
 */
void _pal_lld_setgroupmode(ioportid_t port,
                           ioportmask_t mask,
                           iomode_t mode) {
  syssts_t sts;
  uint32_t pad;

  osalDbgCheck((port == IOPORT1) || (port == IOPORT2));

  sts = osalSysGetStatusAndLockX();
  for (pad = 0U; pad < ING916_GPIO_PADS_PER_PORT; pad++) {
    if ((mask & (1U << pad)) != 0U) {
      set_pad_mode(port, pad, mode);
    }
  }
  osalSysRestoreStatusX(sts);
}

#endif /* HAL_USE_PAL == TRUE */

/** @} */
