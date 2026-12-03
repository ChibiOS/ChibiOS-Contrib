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

/**
 * @file    devices_lib/nand/nand_lfs.c
 * @brief   LittleFS over a generic MTD-style NAND logical block device.
 *
 * @details The lfs_config callbacks translate littlefs block/offset accesses
 *          into the nand_lfs_bd_t operations of the backing NAND driver:
 *          read  -> bd->lread()       (ECC-corrected reads)
 *          prog  -> bd->lwrite_page() per page
 *          erase -> bd->lerase()      (NAND erase block, bad-block aware)
 *
 *          read_size = prog_size = NAND page size, block_size = NAND erase
 *          block size, so every littlefs prog is exactly one full NAND page.
 *
 * @addtogroup NAND
 * @{
 */

#include "hal.h"
#include "nand_lfs.h"

#include <string.h>

/*===========================================================================*/
/* Module local definitions.                                                 */
/*===========================================================================*/

/*===========================================================================*/
/* Module exported variables.                                                */
/*===========================================================================*/

/*===========================================================================*/
/* Module local variables.                                                   */
/*===========================================================================*/

/*===========================================================================*/
/* Module local functions.                                                   */
/*===========================================================================*/

/* littlefs hooks, declared by nand_lfs_config.h (LFS_CONFIG). Memory comes
   from the constant-time TLSF heap when USE_TLSF_HEAP is defined (see
   os/various/tlsf_bindings), otherwise from the ChibiOS first-fit heap.
   CRC is the standard littlefs table. */
#if defined(USE_TLSF_HEAP)
#include "tlsf_bindings.h"
#endif

void *lfs_malloc(size_t size) {

#if defined(USE_TLSF_HEAP)
  return tlsfHeapAlloc(size);
#else
  return chHeapAlloc(NULL, size);
#endif
}

void lfs_free(void *p) {

  if (p != NULL) {
#if defined(USE_TLSF_HEAP)
    tlsfHeapFree(p);
#else
    chHeapFree(p);
#endif
  }
}

uint32_t lfs_crc(uint32_t crc, const void *buffer, size_t size) {
  static const uint32_t rtable[16] = {0x00000000, 0x1db71064, 0x3b6e20c8,
                                      0x26d930ac, 0x76dc4190, 0x6b6b51f4,
                                      0x4db26158, 0x5005713c, 0xedb88320,
                                      0xf00f9344, 0xd6d6a3e8, 0xcb61b38c,
                                      0x9b64c2b0, 0x86d3d2d4, 0xa00ae278,
                                      0xbdbdf21c, };
  const uint8_t *data = (const uint8_t *)buffer;

  for (size_t i = 0; i < size; i++) {
    crc = (crc >> 4) ^ rtable[(crc ^ (data[i] >> 0)) & 0xf];
    crc = (crc >> 4) ^ rtable[(crc ^ (data[i] >> 4)) & 0xf];
  }

  return crc;
}

static uint32_t dist3_page(uint32_t page) {

  return page == 0U ? 0U : 2U * page - 1U;
}

static int lfs_nand_read(const struct lfs_config *c, lfs_block_t block,
                         lfs_off_t off, void *buffer, lfs_size_t size) {
  nand_lfs_t *nl = (nand_lfs_t *)c->context;
  uint8_t *p = (uint8_t *)buffer;

  if (block >= c->block_count || off > c->block_size ||
      size > c->block_size - off) {
    return LFS_ERR_INVAL;
  }
  if (!nl->dist3) {
    if (nl->bd->lread(nl->bd->ctx, nl->base_lblock + block, off, buffer, size)
        != 0) {
      return LFS_ERR_IO;
    }
    return 0;
  }
  while (size > 0U) {
    uint32_t page_size = nl->bd->page_size;
    uint32_t page = off / page_size;
    uint32_t page_off = off % page_size;
    uint32_t len = page_size - page_off;
    uint32_t physical_page = dist3_page(page);

    if (len > size) {
      len = size;
    }
    if (nl->bd->lread(nl->bd->ctx, nl->base_lblock + block,
                      physical_page * page_size + page_off, p, len) != 0) {
      return LFS_ERR_IO;
    }
    off += len;
    size -= len;
    p += len;
  }
  return 0;
}

static int lfs_nand_prog(const struct lfs_config *c, lfs_block_t block,
                         lfs_off_t off, const void *buffer, lfs_size_t size) {
  nand_lfs_t *nl = (nand_lfs_t *)c->context;
  uint32_t page_size = nl->bd->page_size;
  uint32_t lblock = nl->base_lblock + block;
  lfs_off_t o = off;
  lfs_size_t s = size;
  const uint8_t *p = (const uint8_t *)buffer;

  if (block >= c->block_count || off > c->block_size ||
      size > c->block_size - off || off % page_size != 0U ||
      size % page_size != 0U) {
    return LFS_ERR_INVAL;
  }
  /* prog_size == page size, so prog calls are whole pages. */
  while (s > 0U) {
    uint32_t page = (uint32_t)(o / page_size);
    uint32_t len  = page_size;

    if (nl->dist3) {
      page = dist3_page(page);
    }
    if (len > s) {
      len = s;
    }
    if (nl->bd->lwrite_page(nl->bd->ctx, lblock, page, p, len) != 0) {
      return LFS_ERR_IO;
    }
    p += len;
    o += len;
    s -= len;
  }
  return 0;
}

static int lfs_nand_erase(const struct lfs_config *c, lfs_block_t block) {
  nand_lfs_t *nl = (nand_lfs_t *)c->context;

  if (block >= c->block_count) {
    return LFS_ERR_INVAL;
  }
  if (nl->bd->lerase(nl->bd->ctx, nl->base_lblock + block) != 0) {
    return LFS_ERR_IO;
  }
  return 0;
}

static int lfs_nand_sync(const struct lfs_config *c) {

  (void)c;
  return 0;
}

/*===========================================================================*/
/* Module exported functions.                                                */
/*===========================================================================*/

/**
 * @brief   Mounts a LittleFS volume on a NAND logical block device.
 *
 * @param[in] nl              binding object
 * @param[in] bd              backing MTD-style NAND block device ops
 * @param[in] base_lblock     first logical block of the volume
 * @param[in] block_count     number of logical blocks in the volume
 * @param[in] format_on_fail  if true, format when mount reports corruption
 *
 * @return  0 on success, littlefs error code otherwise.
 */
static int nand_lfs_mount_mode(nand_lfs_t *nl, const nand_lfs_bd_t *bd,
                               uint32_t base_lblock, uint32_t block_count,
                               bool format_on_fail, bool dist3) {
  uint32_t lblocks;
  int rc;

  if (nl == NULL || bd == NULL || bd->page_size == 0U ||
      bd->page_size > NAND_CHIP_MAX_PAGE_SIZE || bd->block_size == 0U ||
      bd->block_size % bd->page_size != 0U || bd->lblocks == NULL ||
      bd->lread == NULL || bd->lwrite_page == NULL || bd->lerase == NULL) {
    return LFS_ERR_INVAL;
  }
  if (dist3 && (bd->block_size / bd->page_size < 2U ||
                (bd->block_size / bd->page_size) % 2U != 0U)) {
    return LFS_ERR_INVAL;
  }
  lblocks = bd->lblocks(bd->ctx);
  if (base_lblock >= lblocks || block_count == 0U ||
      block_count > lblocks - base_lblock) {
    return LFS_ERR_INVAL;
  }

  memset(nl, 0, sizeof(*nl));
  nl->bd = bd;
  nl->base_lblock = base_lblock;
  nl->dist3 = dist3;

  nl->cfg.context         = nl;
  nl->cfg.read_size       = bd->page_size;
  nl->cfg.prog_size       = bd->page_size;
  nl->cfg.block_size      = dist3 ? bd->block_size / 2U : bd->block_size;
  nl->cfg.block_count     = block_count;
  nl->cfg.block_cycles    = 500;
  nl->cfg.cache_size      = bd->page_size;
  nl->cfg.lookahead_size  = sizeof(nl->lookahead);
  nl->cfg.read_buffer     = nl->read_buf;
  nl->cfg.prog_buffer     = nl->prog_buf;
  nl->cfg.lookahead_buffer = nl->lookahead;
  nl->cfg.read            = lfs_nand_read;
  nl->cfg.prog            = lfs_nand_prog;
  nl->cfg.erase           = lfs_nand_erase;
  nl->cfg.sync            = lfs_nand_sync;

  rc = lfs_mount(&nl->lfs, &nl->cfg);
  if (rc == LFS_ERR_CORRUPT && format_on_fail) {
    rc = lfs_format(&nl->lfs, &nl->cfg);
    if (rc == LFS_ERR_OK) {
      rc = lfs_mount(&nl->lfs, &nl->cfg);
    }
  }
  if (rc == LFS_ERR_OK) {
    nl->mounted = true;
  }
  return rc;
}

int nand_lfs_mount(nand_lfs_t *nl, const nand_lfs_bd_t *bd,
                   uint32_t base_lblock, uint32_t block_count,
                   bool format_on_fail) {

  return nand_lfs_mount_mode(nl, bd, base_lblock, block_count, format_on_fail,
                             false);
}

int nand_lfs_mount_dist3(nand_lfs_t *nl, const nand_lfs_bd_t *bd,
                         uint32_t base_lblock, uint32_t block_count,
                         bool format_on_fail) {

  return nand_lfs_mount_mode(nl, bd, base_lblock, block_count, format_on_fail,
                             true);
}

int nand_lfs_unmount(nand_lfs_t *nl) {
  int rc = lfs_unmount(&nl->lfs);

  if (rc == LFS_ERR_OK) {
    nl->mounted = false;
  }
  return rc;
}

lfs_t *nand_lfs_handle(nand_lfs_t *nl) {

  return &nl->lfs;
}

/** @} */
