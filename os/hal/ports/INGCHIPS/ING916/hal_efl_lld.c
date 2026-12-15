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
 * @file    ING916/hal_efl_lld.c
 * @brief   ING916 embedded flash driver code.
 * @details SDK routines used, all of them called the way the stock keyboard
 *          firmware calls them:
 *          - erase_flash_sector(): ROM erase-and-program of one sector with
 *            the word 0xFFFFFFFF. Called with interrupts enabled, like the
 *            stock firmware does: the ROM routine takes care of code
 *            running from flash. No interrupt runs during it all the same
 *            (likely because the handlers run from flash): measured on the GMK68, an erase
 *            takes 18.7 ms and holds every interrupt off for all of it,
 *            system ticks included.
 *          - write_flash(): ROM page program, interrupts masked for each
 *            page (up to about 4 ms a page, measured), then a D-cache flush so that memory-mapped reads see the
 *            new data. It refuses to program a bit from 0 to 1, and checks
 *            the result.
 *          write_flash() needs its source in RAM, so data goes through a
 *          small stack buffer.
 *
 * @addtogroup HAL_EFL
 * @{
 */

#include <string.h>

#include "hal.h"

#if (HAL_USE_EFL == TRUE) || defined(__DOXYGEN__)

#include "eflash.h"

/*===========================================================================*/
/* Driver local definitions.                                                 */
/*===========================================================================*/

/* Bytes copied to RAM per write_flash() call.*/
#define PROGRAM_CHUNK               64U

/*===========================================================================*/
/* Driver exported variables.                                                */
/*===========================================================================*/

/**
 * @brief   EFL1 driver identifier.
 */
EFlashDriver EFLD1;

/*===========================================================================*/
/* Driver local variables and types.                                         */
/*===========================================================================*/

static const flash_descriptor_t efl_lld_descriptor = {
  .attributes       = FLASH_ATTR_ERASED_IS_ONE |
                      FLASH_ATTR_MEMORY_MAPPED,
  .page_size        = ING916_FLASH_PAGE_SIZE,
  .sectors_count    = ING916_EFL_SECTORS,
  .sectors          = NULL,
  .sectors_size     = ING916_FLASH_SECTOR_SIZE,
  .address          = (uint8_t *)ING916_EFL_BASE,
  .size             = ING916_EFL_SIZE
};

/*===========================================================================*/
/* Driver local functions.                                                   */
/*===========================================================================*/

static uint32_t sector_address(flash_sector_t sector) {

  return ING916_EFL_BASE + ((uint32_t)sector * ING916_FLASH_SECTOR_SIZE);
}

static flash_error_t erase_sector(flash_sector_t sector) {

  if (erase_flash_sector(sector_address(sector)) != 0) {
    return FLASH_ERROR_ERASE;
  }
  return FLASH_NO_ERROR;
}

/*===========================================================================*/
/* Driver interrupt handlers.                                                */
/*===========================================================================*/

/*===========================================================================*/
/* Driver exported functions.                                                */
/*===========================================================================*/

/**
 * @brief   Low level Embedded Flash driver initialization.
 *
 * @notapi
 */
void efl_lld_init(void) {

  eflObjectInit(&EFLD1);
  EFLD1.erase_result = FLASH_NO_ERROR;
}

/**
 * @brief   Configures and activates the Embedded Flash peripheral.
 * @note    Nothing to do: the ROM routines need no setup.
 *
 * @param[in] eflp      pointer to a @p EFlashDriver structure
 *
 * @notapi
 */
void efl_lld_start(EFlashDriver *eflp) {

  eflp->erase_result = FLASH_NO_ERROR;
}

/**
 * @brief   Deactivates the Embedded Flash peripheral.
 *
 * @param[in] eflp      pointer to a @p EFlashDriver structure
 *
 * @notapi
 */
void efl_lld_stop(EFlashDriver *eflp) {

  (void)eflp;
}

/**
 * @brief   Gets the flash descriptor structure.
 *
 * @param[in] instance  pointer to a @p EFlashDriver instance
 * @return              A flash device descriptor.
 *
 * @notapi
 */
const flash_descriptor_t *efl_lld_get_descriptor(void *instance) {

  (void)instance;
  return &efl_lld_descriptor;
}

/**
 * @brief   Read operation.
 *
 * @param[in] instance  pointer to a @p EFlashDriver instance
 * @param[in] offset    flash offset
 * @param[in] n         number of bytes to be read
 * @param[out] rp       pointer to the data buffer
 * @return              An error code.
 * @retval FLASH_NO_ERROR           if there is no erase operation in progress.
 * @retval FLASH_BUSY_ERASING       if there is an erase operation in progress.
 *
 * @notapi
 */
flash_error_t efl_lld_read(void *instance, flash_offset_t offset,
                           size_t n, uint8_t *rp) {
  EFlashDriver *devp = (EFlashDriver *)instance;

  osalDbgCheck((instance != NULL) && (rp != NULL) && (n > 0U));
  osalDbgCheck((size_t)offset + n <= (size_t)efl_lld_descriptor.size);
  osalDbgAssert((devp->state == FLASH_READY) || (devp->state == FLASH_ERASE),
                "invalid state");

  /* No reading while erasing.*/
  if (devp->state == FLASH_ERASE) {
    return FLASH_BUSY_ERASING;
  }

  devp->state = FLASH_READ;
  memcpy(rp, efl_lld_descriptor.address + offset, n);
  devp->state = FLASH_READY;

  return FLASH_NO_ERROR;
}

/**
 * @brief   Program operation.
 * @note    Only bits that read 1 can be programmed; programming a 0 bit
 *          back to 1 fails with @p FLASH_ERROR_PROGRAM and writes nothing
 *          of that chunk.
 *
 * @param[in] instance  pointer to a @p EFlashDriver instance
 * @param[in] offset    flash offset
 * @param[in] n         number of bytes to be programmed
 * @param[in] pp        pointer to the data buffer
 * @return              An error code.
 * @retval FLASH_NO_ERROR           if there is no erase operation in progress.
 * @retval FLASH_BUSY_ERASING       if there is an erase operation in progress.
 * @retval FLASH_ERROR_PROGRAM      if the program operation failed.
 *
 * @notapi
 */
flash_error_t efl_lld_program(void *instance, flash_offset_t offset,
                              size_t n, const uint8_t *pp) {
  EFlashDriver *devp = (EFlashDriver *)instance;
  flash_error_t err = FLASH_NO_ERROR;

  osalDbgCheck((instance != NULL) && (pp != NULL) && (n > 0U));
  osalDbgCheck((size_t)offset + n <= (size_t)efl_lld_descriptor.size);
  osalDbgAssert((devp->state == FLASH_READY) || (devp->state == FLASH_ERASE),
                "invalid state");

  /* No programming while erasing.*/
  if (devp->state == FLASH_ERASE) {
    return FLASH_BUSY_ERASING;
  }

  devp->state = FLASH_PGM;

  while (n > 0U) {
    uint32_t buf[PROGRAM_CHUNK / sizeof (uint32_t)];
    size_t chunk = n < PROGRAM_CHUNK ? n : PROGRAM_CHUNK;

    memcpy(buf, pp, chunk);
    if (write_flash(ING916_EFL_BASE + offset, (const uint8_t *)buf,
                    (uint32_t)chunk) != 0) {
      err = FLASH_ERROR_PROGRAM;
      break;
    }
    offset += chunk;
    pp     += chunk;
    n      -= chunk;
  }

  devp->state = FLASH_READY;

  return err;
}

/**
 * @brief   Starts a whole-device erase operation.
 * @details Erases every sector of the exposed area, which is not the whole
 *          chip flash. Done when this returns.
 *
 * @param[in] instance  pointer to a @p EFlashDriver instance
 * @return              An error code.
 * @retval FLASH_NO_ERROR           if there is no erase operation in progress.
 * @retval FLASH_BUSY_ERASING       if there is an erase operation in progress.
 *
 * @notapi
 */
flash_error_t efl_lld_start_erase_all(void *instance) {
  EFlashDriver *devp = (EFlashDriver *)instance;
  flash_sector_t sector;

  osalDbgCheck(instance != NULL);
  osalDbgAssert((devp->state == FLASH_READY) || (devp->state == FLASH_ERASE),
                "invalid state");

  /* No erasing while erasing.*/
  if (devp->state == FLASH_ERASE) {
    return FLASH_BUSY_ERASING;
  }

  devp->state = FLASH_ERASE;
  devp->erase_result = FLASH_NO_ERROR;
  for (sector = 0U; sector < efl_lld_descriptor.sectors_count; sector++) {
    if (erase_sector(sector) != FLASH_NO_ERROR) {
      devp->erase_result = FLASH_ERROR_ERASE;
    }
  }

  return FLASH_NO_ERROR;
}

/**
 * @brief   Starts an sector erase operation.
 * @details Done when this returns; the result comes from the next
 *          query.
 *
 * @param[in] instance  pointer to a @p EFlashDriver instance
 * @param[in] sector    sector to be erased
 * @return              An error code.
 * @retval FLASH_NO_ERROR           if there is no erase operation in progress.
 * @retval FLASH_BUSY_ERASING       if there is an erase operation in progress.
 *
 * @notapi
 */
flash_error_t efl_lld_start_erase_sector(void *instance,
                                         flash_sector_t sector) {
  EFlashDriver *devp = (EFlashDriver *)instance;

  osalDbgCheck(instance != NULL);
  osalDbgCheck(sector < efl_lld_descriptor.sectors_count);
  osalDbgAssert((devp->state == FLASH_READY) || (devp->state == FLASH_ERASE),
                "invalid state");

  /* No erasing while erasing.*/
  if (devp->state == FLASH_ERASE) {
    return FLASH_BUSY_ERASING;
  }

  devp->state = FLASH_ERASE;
  devp->erase_result = erase_sector(sector);

  return FLASH_NO_ERROR;
}

/**
 * @brief   Queries the driver for erase operation progress.
 * @details Erases complete synchronously, so this only ends the erase state
 *          and returns its result.
 *
 * @param[in] instance  pointer to a @p EFlashDriver instance
 * @param[out] msec     recommended time, in milliseconds, that
 *                      should be spent before calling this
 *                      function again, can be @p NULL
 * @return              An error code.
 * @retval FLASH_NO_ERROR           if there is no erase operation in progress.
 * @retval FLASH_ERROR_ERASE        if the erase operation failed.
 *
 * @api
 */
flash_error_t efl_lld_query_erase(void *instance, uint32_t *msec) {
  EFlashDriver *devp = (EFlashDriver *)instance;
  flash_error_t err = FLASH_NO_ERROR;

  osalDbgCheck(instance != NULL);

  if (msec != NULL) {
    *msec = 0U;
  }
  if (devp->state == FLASH_ERASE) {
    err = devp->erase_result;
    devp->erase_result = FLASH_NO_ERROR;
    devp->state = FLASH_READY;
  }

  return err;
}

/**
 * @brief   Returns the erase state of a sector.
 *
 * @param[in] instance  pointer to a @p EFlashDriver instance
 * @param[in] sector    sector to be verified
 * @return              An error code.
 * @retval FLASH_NO_ERROR           if the sector is erased.
 * @retval FLASH_BUSY_ERASING       if there is an erase operation in progress.
 * @retval FLASH_ERROR_VERIFY       if the verify operation failed.
 *
 * @notapi
 */
flash_error_t efl_lld_verify_erase(void *instance, flash_sector_t sector) {
  EFlashDriver *devp = (EFlashDriver *)instance;
  const uint32_t *p;
  uint32_t i;

  osalDbgCheck(instance != NULL);
  osalDbgCheck(sector < efl_lld_descriptor.sectors_count);
  osalDbgAssert((devp->state == FLASH_READY) || (devp->state == FLASH_ERASE),
                "invalid state");

  /* No verifying while erasing.*/
  if (devp->state == FLASH_ERASE) {
    return FLASH_BUSY_ERASING;
  }

  p = (const uint32_t *)sector_address(sector);
  for (i = 0U; i < ING916_FLASH_SECTOR_SIZE / sizeof (uint32_t); i++) {
    if (p[i] != 0xFFFFFFFFU) {
      return FLASH_ERROR_VERIFY;
    }
  }

  return FLASH_NO_ERROR;
}

#endif /* HAL_USE_EFL == TRUE */

/** @} */
