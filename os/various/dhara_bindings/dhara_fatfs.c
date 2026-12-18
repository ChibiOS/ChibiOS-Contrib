/*
    ChibiOS - Copyright (C) 2026 Xael South.

    Licensed under the Apache License, Version 2.0 (the "License");
    you may not use this file except in compliance with the License.
    You may obtain a copy of the License at

        http://www.apache.org/licenses/LICENSE-2.0
*/

#include "dhara_fatfs.h"

#include <stddef.h>

DSTATUS dhara_fatfs_status(const dhara_bindings_t *binding) {
  uint32_t size;

  if (binding == NULL || !binding->ready) return STA_NOINIT;
  size = 1U << binding->map.journal.nand->log2_page_size;
  return size >= FF_MIN_SS && size <= FF_MAX_SS ? 0U : STA_NOINIT;
}

DRESULT dhara_fatfs_read(dhara_bindings_t *binding, BYTE *buffer,
                         LBA_t sector, UINT count) {
  if (binding == NULL || buffer == NULL || count == 0U ||
      sector >= binding->sector_count || count > binding->sector_count - sector) {
    return RES_PARERR;
  }
  if (dhara_fatfs_status(binding) & STA_NOINIT) return RES_NOTRDY;
  return dhara_bindings_read(binding, (uint32_t)sector, buffer, count) == 0 ?
         RES_OK : RES_ERROR;
}

DRESULT dhara_fatfs_write(dhara_bindings_t *binding, const BYTE *buffer,
                          LBA_t sector, UINT count) {
  if (binding == NULL || buffer == NULL || count == 0U ||
      sector >= binding->sector_count || count > binding->sector_count - sector) {
    return RES_PARERR;
  }
  if (dhara_fatfs_status(binding) & STA_NOINIT) return RES_NOTRDY;
  return dhara_bindings_write(binding, (uint32_t)sector, buffer, count) == 0 ?
         RES_OK : RES_ERROR;
}

DRESULT dhara_fatfs_ioctl(dhara_bindings_t *binding, BYTE cmd, void *buffer) {
  if (dhara_fatfs_status(binding) & STA_NOINIT) return RES_NOTRDY;
  switch (cmd) {
  case CTRL_SYNC:
    return dhara_bindings_sync(binding) == 0 ? RES_OK : RES_ERROR;
  case GET_SECTOR_COUNT:
    if (buffer == NULL) return RES_PARERR;
    *(LBA_t *)buffer = binding->sector_count;
    return RES_OK;
  case GET_SECTOR_SIZE:
    if (buffer == NULL) return RES_PARERR;
    *(WORD *)buffer = (WORD)(1U << binding->map.journal.nand->log2_page_size);
    return RES_OK;
  case GET_BLOCK_SIZE:
    if (buffer == NULL) return RES_PARERR;
    *(DWORD *)buffer = 1U;
    return RES_OK;
  default:
    return RES_PARERR;
  }
}
