/*
    ChibiOS - Copyright (C) 2026 Xael South.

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

#include "hal.h"
#include "board.h"

#if defined(BOARD_IMX23_EVK) && defined(BOARD_ENC28J60) && IMX23_HELLO_SHELL_ONLY

#include "ff.h"
#include "diskio.h"
#include "ramdisk.h"
#if defined(NAND_DHARA)
#include "nand_dhara.h"
#include "dhara_fatfs.h"
#endif

extern RamDisk ramfs_disk;

DSTATUS disk_status(BYTE drive) {
#if defined(NAND_DHARA)
  if (drive == 1U) {
    return dhara_fatfs_status(nand_dhara_binding());
  }
#endif
  if (drive != 0U || blkGetDriverState(&ramfs_disk) != BLK_READY) {
    return STA_NOINIT;
  }
  return blkIsWriteProtected(&ramfs_disk) ? STA_PROTECT : 0U;
}

DSTATUS disk_initialize(BYTE drive) {
  return disk_status(drive);
}

static bool valid_range(LBA_t sector, UINT count) {
  return count != 0U && sector < ramfs_disk.blk_num &&
         count <= ramfs_disk.blk_num - sector;
}

DRESULT disk_read(BYTE drive, BYTE *buffer, LBA_t sector, UINT count) {
#if defined(NAND_DHARA)
  if (drive == 1U) {
    return dhara_fatfs_read(nand_dhara_binding(), buffer, sector, count);
  }
#endif
  if (drive != 0U || buffer == NULL || !valid_range(sector, count)) {
    return RES_PARERR;
  }
  if (disk_status(drive) & STA_NOINIT) return RES_NOTRDY;
  return blkRead(&ramfs_disk, sector, buffer, count) ? RES_ERROR : RES_OK;
}

DRESULT disk_write(BYTE drive, const BYTE *buffer, LBA_t sector, UINT count) {
  DSTATUS status;
#if defined(NAND_DHARA)
  if (drive == 1U) {
    return dhara_fatfs_write(nand_dhara_binding(), buffer, sector, count);
  }
#endif
  if (drive != 0U || buffer == NULL || !valid_range(sector, count)) {
    return RES_PARERR;
  }
  status = disk_status(drive);
  if (status & STA_NOINIT) return RES_NOTRDY;
  if (status & STA_PROTECT) return RES_WRPRT;
  return blkWrite(&ramfs_disk, sector, buffer, count) ? RES_ERROR : RES_OK;
}

DRESULT disk_ioctl(BYTE drive, BYTE cmd, void *buffer) {
#if defined(NAND_DHARA)
  if (drive == 1U) {
    return dhara_fatfs_ioctl(nand_dhara_binding(), cmd, buffer);
  }
#endif
  if (drive != 0U) return RES_PARERR;
  if (disk_status(drive) & STA_NOINIT) return RES_NOTRDY;
  switch (cmd) {
  case CTRL_SYNC:
    return blkSync(&ramfs_disk) ? RES_ERROR : RES_OK;
  case GET_SECTOR_COUNT:
    if (buffer == NULL) return RES_PARERR;
    *(LBA_t *)buffer = ramfs_disk.blk_num;
    return RES_OK;
#if FF_MAX_SS != FF_MIN_SS
  case GET_SECTOR_SIZE:
    if (buffer == NULL) return RES_PARERR;
    *(WORD *)buffer = ramfs_disk.blk_size;
    return RES_OK;
#endif
  case GET_BLOCK_SIZE:
    if (buffer == NULL) return RES_PARERR;
    *(DWORD *)buffer = 1U;
    return RES_OK;
  default:
    return RES_PARERR;
  }
}

#endif
