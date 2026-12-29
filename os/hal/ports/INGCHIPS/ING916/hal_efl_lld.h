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
 * @file    ING916/hal_efl_lld.h
 * @brief   ING916 embedded flash driver header.
 * @details The flash device this driver exposes is only the settings area,
 *          not the whole chip flash: offset 0 is @p ING916_EFL_BASE. The
 *          platform binary, the app and the vendor bootloader cannot be
 *          reached through it.
 *
 *          Erase and program go through the INGCHIPS SDK's flash routines
 *          (BSP/eflash.c), which call the chip's mask ROM, exactly as the
 *          stock keyboard firmware does. They block: an erase is finished
 *          when flashStartEraseSector() returns.
 *
 * @addtogroup HAL_EFL
 * @{
 */

#ifndef HAL_EFL_LLD_H
#define HAL_EFL_LLD_H

#if (HAL_USE_EFL == TRUE) || defined(__DOXYGEN__)

/*===========================================================================*/
/* Driver constants.                                                         */
/*===========================================================================*/

/*===========================================================================*/
/* Driver pre-compile time settings.                                         */
/*===========================================================================*/

/**
 * @name    Configuration options
 * @{
 */
/**
 * @brief   Start of the flash area the driver exposes.
 * @note    Must be sector aligned, at or above the end of the app area.
 */
#if !defined(ING916_EFL_BASE) || defined(__DOXYGEN__)
#define ING916_EFL_BASE                     ING916_SETTINGS_BASE
#endif

/**
 * @brief   Size of the flash area the driver exposes.
 * @note    Must be a multiple of the sector size, and the area must end
 *          at or below the vendor bootloader.
 */
#if !defined(ING916_EFL_SIZE) || defined(__DOXYGEN__)
#define ING916_EFL_SIZE                     ING916_SETTINGS_SIZE
#endif
/** @} */

/*===========================================================================*/
/* Derived constants and error checks.                                       */
/*===========================================================================*/

#if (ING916_EFL_BASE % ING916_FLASH_SECTOR_SIZE) != 0U
#error "ING916_EFL_BASE is not sector aligned"
#endif

#if ((ING916_EFL_SIZE % ING916_FLASH_SECTOR_SIZE) != 0U) ||                 \
    (ING916_EFL_SIZE == 0U)
#error "ING916_EFL_SIZE is not a non-zero multiple of the sector size"
#endif

#if ING916_EFL_BASE < ING916_APP_FLASH_END
#error "ING916_EFL_BASE overlaps the app area"
#endif

#if (ING916_EFL_BASE + ING916_EFL_SIZE) > ING916_BOOTLOADER_BASE
#error "ING916_EFL_BASE/ING916_EFL_SIZE overlap the vendor bootloader"
#endif

/**
 * @brief   Number of sectors in the exposed area.
 */
#define ING916_EFL_SECTORS                  (ING916_EFL_SIZE /              \
                                             ING916_FLASH_SECTOR_SIZE)

/*===========================================================================*/
/* Driver data structures and types.                                         */
/*===========================================================================*/

/*===========================================================================*/
/* Driver macros.                                                            */
/*===========================================================================*/

/**
 * @brief   Low level fields of the embedded flash driver structure.
 */
#define efl_lld_driver_fields                                               \
  /* Result of the last erase, returned by the next query.*/                \
  flash_error_t             erase_result;

/**
 * @brief   Low level fields of the embedded flash configuration structure.
 */
#define efl_lld_config_fields                                               \
  /* Dummy configuration, it is not needed.*/                               \
  uint32_t                  dummy;

/*===========================================================================*/
/* External declarations.                                                    */
/*===========================================================================*/

#if !defined(__DOXYGEN__)
extern EFlashDriver EFLD1;
#endif

#ifdef __cplusplus
extern "C" {
#endif
  void efl_lld_init(void);
  void efl_lld_start(EFlashDriver *eflp);
  void efl_lld_stop(EFlashDriver *eflp);
  const flash_descriptor_t *efl_lld_get_descriptor(void *instance);
  flash_error_t efl_lld_read(void *instance, flash_offset_t offset,
                             size_t n, uint8_t *rp);
  flash_error_t efl_lld_program(void *instance, flash_offset_t offset,
                                size_t n, const uint8_t *pp);
  flash_error_t efl_lld_start_erase_all(void *instance);
  flash_error_t efl_lld_start_erase_sector(void *instance,
                                           flash_sector_t sector);
  flash_error_t efl_lld_query_erase(void *instance, uint32_t *msec);
  flash_error_t efl_lld_verify_erase(void *instance, flash_sector_t sector);
#ifdef __cplusplus
}
#endif

#endif /* HAL_USE_EFL == TRUE */

#endif /* HAL_EFL_LLD_H */

/** @} */
