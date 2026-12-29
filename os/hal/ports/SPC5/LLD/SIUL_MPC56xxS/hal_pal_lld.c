/*
    ChibiOS - Copyright (C) 2026 Fabien Poussin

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
 * @file    SIUL_MPC56xxS/hal_pal_lld.c
 * @brief   MPC56xxS SIUL low level driver code.
 *
 * @addtogroup PAL
 * @{
 */

#include "hal.h"

#if HAL_USE_PAL || defined(__DOXYGEN__)

/*===========================================================================*/
/* Driver local definitions.                                                 */
/*===========================================================================*/

/**
 * @name    JTAG pads
 * @{
 */
#define JTAG_FIRST_PCR              PAL_SPC5_PCR(PORT_H, 0U)
#define JTAG_LAST_PCR               PAL_SPC5_PCR(PORT_H, 3U)
/** @} */

/*===========================================================================*/
/* Driver exported variables.                                                */
/*===========================================================================*/

/*===========================================================================*/
/* Driver local variables and types.                                         */
/*===========================================================================*/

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
 * @brief   MPC56xxS I/O ports configuration.
 *
 * @param[in] config    the MPC56xxS ports configuration
 *
 * @notapi
 */
void _pal_lld_init(const PALConfig *config) {
  const spc_siu_init_t *ip;
  uint32_t i;

  /* SIUL clock enabled.*/
  halSPCSetPeripheralClockMode(SPC5_SIUL_PCTL, SPC5_SIUL_START_PCTL);

  /* Initialize PCR registers for undefined pads, the JTAG pads are not meant
     to be reprogrammed.*/
  if (config->default_mode != PAL_MODE_RESET) {
    for (i = 0U; i < SPC5_SIUL_NUM_GPIOS; i++) {
      if ((i < JTAG_FIRST_PCR) || (i > JTAG_LAST_PCR)) {
        SIU.PCR[i] = config->default_mode;
      }
    }
  }

  /* Initialize PADSEL registers.*/
  for (i = 0U; i < SPC5_SIUL_NUM_PADSELS; i++) {
    SIU.PSMI[i] = config->padsels[i];
  }

  /* Initialize PCR registers for defined pads.*/
  for (ip = config->inits; ip->pcr_index != -1; ip++) {
    SIU.GPDO[ip->pcr_index] = ip->gpdo_value;
    SIU.PCR[ip->pcr_index]  = ip->pcr_value;
  }
}

/**
 * @brief   Reads a port from the parallel registers.
 * @note    A port can be split over two registers.
 *
 * @param[in] regs      pointer to the @p PGPDI or @p PGPDO registers
 * @param[in] port      port identifier
 * @return              The port bits, bits not implemented are zero.
 *
 * @notapi
 */
ioportmask_t _pal_lld_read(const volatile uint32_t *regs, ioportid_t port) {
  uint32_t first = PAL_SPC5_PORT_FIRST(port);
  uint32_t mask  = PAL_SPC5_PORT_MASK(port);
  uint32_t shift = first % 32U;
  uint32_t value = regs[first / 32U] << shift;

  /* The next register must not be accessed if not required, it could not
     exist.*/
  if ((shift > 16U) && ((mask & ((1U << (shift - 16U)) - 1U)) != 0U)) {
    value |= regs[(first / 32U) + 1U] >> (32U - shift);
  }

  return (ioportmask_t)((value >> 16) & mask);
}

/**
 * @brief   Writes the specified bits of a port.
 * @details The masked parallel registers are used, the other pads are not
 *          affected and no read-modify-write is performed.
 * @note    A port can be split over two registers, in this case the two parts
 *          are not written at the same time.
 *
 * @param[in] port      port identifier
 * @param[in] mask      mask of the bits to be written
 * @param[in] bits      bits to be written
 *
 * @notapi
 */
void _pal_lld_write(ioportid_t port, uint32_t mask, uint32_t bits) {
  uint32_t first = PAL_SPC5_PORT_FIRST(port);
  uint32_t shift = first % 16U;

  mask = ((mask & PAL_SPC5_PORT_MASK(port)) << 16) >> shift;
  bits = (bits << 16) >> shift;

  /* Mask in the most significant half word, data in the other one.*/
  if ((mask >> 16) != 0U) {
    SIU.MPGPDO[first / 16U] = (mask & 0xFFFF0000U) | (bits >> 16);
  }
  if ((mask & 0xFFFFU) != 0U) {
    SIU.MPGPDO[(first / 16U) + 1U] = (mask << 16) | (bits & 0xFFFFU);
  }
}

/**
 * @brief   Pads mode setup.
 * @details This function programs a pads group belonging to the same port
 *          with the specified mode.
 *
 * @param[in] port      the port identifier
 * @param[in] mask      the group mask
 * @param[in] mode      the mode
 *
 * @notapi
 */
void _pal_lld_setgroupmode(ioportid_t port, uint32_t mask, iomode_t mode) {
  uint32_t pad;

  mask &= PAL_SPC5_PORT_MASK(port);
  for (pad = 0U; pad < PAL_IOPORTS_WIDTH; pad++) {
    if ((mask & PAL_PORT_BIT(pad)) != 0U) {
      SIU.PCR[PAL_SPC5_PCR(port, pad)] = mode;
    }
  }
}

#endif /* HAL_USE_PAL */

/** @} */
