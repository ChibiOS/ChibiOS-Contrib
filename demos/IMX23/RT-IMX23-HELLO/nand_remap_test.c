/*
    ChibiOS - Copyright (C) 2026 Xael South.

    Licensed under the Apache License, Version 2.0 (the "License");
    you may not use this file except in compliance with the License.
    You may obtain a copy of the License at

        http://www.apache.org/licenses/LICENSE-2.0
*/

#include "nand_remap_test.h"
#include "nand_remap.h"
#include "chprintf.h"

#include <string.h>

#define TEST_FIRST_BLOCK 8128U
#define TEST_END_BLOCK   8192U
#define TEST_BLOCKS      48U
#define TEST_COPY_PAGES  126U

static const uint32_t journal_slots[] = {
  8128U, 8129U, 8130U, 8131U, 8132U, 8133U
};
static nand_cow_device_t device;
static nand_remap_t remap;
static uint8_t current[512], next[512], used[8];
static uint8_t record[4096], journal_page[4096], expected[4096], actual[4096];

static bool supported(const IMX23NANDDriver *nand) {
  static const uint8_t expected_id[] = {0xecU, 0xd7U, 0xd5U,
                                        0x29U, 0x38U, 0x41U};

  return nand != NULL && nand->ready &&
         nand->geo.id_len >= sizeof(expected_id) &&
         memcmp(nand->geo.id, expected_id, sizeof(expected_id)) == 0 &&
         nand->geo.blocks == TEST_END_BLOCK && nand->geo.page_size == 4096U &&
         nand->geo.pages_per_block == 128U;
}

int nand_remap_test_scan(BaseSequentialStream *chp, IMX23NANDDriver *nand) {
  uint8_t oob[IMX23_NAND_MAX_OOB_SIZE];

  if (chp == NULL || !supported(nand)) {
    return NAND_COW_ERR_INVAL;
  }
  for (uint32_t block = TEST_FIRST_BLOCK; block < TEST_END_BLOCK; block++) {
    uint32_t nonempty = 0U;
    for (uint32_t page = 0U; page < nand->geo.pages_per_block; page++) {
      int rc = imx23_nand_read_page_raw(
          nand, block * nand->geo.pages_per_block + page, actual, oob);
      bool dirty = false;

      if (rc != IMX23_NAND_OK) {
        chprintf(chp, "scan block %lu page %lu failed: %d\r\n",
                 (unsigned long)block, (unsigned long)page, rc);
        return rc;
      }
      for (uint32_t i = 0U; i < nand->geo.page_size && !dirty; i++) {
        dirty = actual[i] != 0xffU;
      }
      for (uint32_t i = 0U; i < nand->geo.oob_size && !dirty; i++) {
        dirty = oob[i] != 0xffU;
      }
      nonempty += dirty ? 1U : 0U;
    }
    chprintf(chp, "block %lu: %s, %lu pages not all FF\r\n",
             (unsigned long)block,
             imx23_nand_is_bad(nand, block) ? "bad" : "good",
             (unsigned long)nonempty);
  }
  return NAND_COW_OK;
}

static int read_page(void *ctx, uint32_t block, uint32_t page, uint8_t *data) {
  IMX23NANDDriver *nand = ctx;
  int rc;

  if (block < TEST_FIRST_BLOCK || block >= TEST_END_BLOCK ||
      page >= nand->geo.pages_per_block) {
    return NAND_COW_ERR_IO;
  }
  rc = imx23_nand_pread(nand, block, page * nand->geo.page_size,
                        data, nand->geo.page_size);

  if (rc == IMX23_NAND_ERR_ECC) {
    return NAND_JOURNAL_DEVICE_CORRUPT;
  }
  return rc == IMX23_NAND_OK ? 0 : NAND_COW_ERR_IO;
}

static int write_page(void *ctx, uint32_t block, uint32_t page,
                      const uint8_t *data) {
  IMX23NANDDriver *nand = ctx;
  int rc;

  if (block < TEST_FIRST_BLOCK || block >= TEST_END_BLOCK ||
      page >= nand->geo.pages_per_block) {
    return NAND_COW_ERR_IO;
  }
  rc = imx23_nand_pwrite_page(nand, block, page, data);

  if (rc == IMX23_NAND_ERR_PROG) {
    return NAND_COW_DEVICE_BAD;
  }
  return rc == IMX23_NAND_OK ? 0 : NAND_COW_ERR_IO;
}

static int erase_block(void *ctx, uint32_t block) {
  int rc;

  if (block < TEST_FIRST_BLOCK || block >= TEST_END_BLOCK) {
    return NAND_COW_ERR_IO;
  }
  rc = imx23_nand_erase_block(ctx, block);

  if (rc == IMX23_NAND_ERR_ERASE) {
    return NAND_COW_DEVICE_BAD;
  }
  return rc == IMX23_NAND_OK ? 0 : NAND_COW_ERR_IO;
}

static int is_bad(void *ctx, uint32_t block) {
  if (block < TEST_FIRST_BLOCK || block >= TEST_END_BLOCK) {
    return NAND_COW_ERR_IO;
  }
  return imx23_nand_is_bad(ctx, block) ? 1 : 0;
}

static uint32_t lblocks(void *ctx) {
  (void)ctx;
  return TEST_BLOCKS;
}

static int lread(void *ctx, uint32_t block, uint32_t off,
                 uint8_t *data, uint32_t size) {
  return nand_remap_read(ctx, block, off, data, size);
}

static int lwrite_page(void *ctx, uint32_t block, uint32_t page,
                       const uint8_t *data, uint32_t size) {
  if (size != 4096U) {
    return NAND_COW_ERR_INVAL;
  }
  return nand_remap_program(ctx, block, page, data);
}

static int lerase(void *ctx, uint32_t block) {
  return nand_remap_erase(ctx, block);
}

static const nand_lfs_bd_t bd = {
  .ctx = &remap,
  .page_size = 4096U,
  .block_size = 4096U * 128U,
  .lblocks = lblocks,
  .lread = lread,
  .lwrite_page = lwrite_page,
  .lerase = lerase,
};

int nand_remap_test_mount(nand_lfs_t *volume, IMX23NANDDriver *nand,
                          bool format) {
  nand_remap_config_t cfg;
  int rc;

  if (volume == NULL || volume->mounted || !supported(nand)) {
    return NAND_COW_ERR_INVAL;
  }
  for (uint32_t i = 0U; i < sizeof(journal_slots) / sizeof(journal_slots[0]);
       i++) {
    if (imx23_nand_is_bad(nand, journal_slots[i])) {
      return NAND_COW_ERR_DEST_BAD;
    }
  }
  device.ctx = nand;
  device.block_count = nand->geo.blocks;
  device.pages_per_block = nand->geo.pages_per_block;
  device.page_size = nand->geo.page_size;
  device.read_page = read_page;
  device.write_page = write_page;
  device.erase_block = erase_block;
  memset(&cfg, 0, sizeof(cfg));
  cfg.dev = &device;
  cfg.first_block = TEST_FIRST_BLOCK;
  cfg.end_block = TEST_END_BLOCK;
  cfg.logical_blocks = TEST_BLOCKS;
  cfg.copy_pages = TEST_COPY_PAGES;
  cfg.journal_slots = journal_slots;
  cfg.journal_slot_count = sizeof(journal_slots) / sizeof(journal_slots[0]);
  cfg.volume_id = 0x31545645U;
  cfg.is_bad = is_bad;
  cfg.current = current;
  cfg.next = next;
  cfg.payload_capacity = sizeof(current);
  cfg.used = used;
  cfg.used_capacity = sizeof(used);
  cfg.journal_record = record;
  cfg.journal_record_capacity = sizeof(record);
  cfg.journal_page = journal_page;
  cfg.copy_expected = expected;
  cfg.copy_actual = actual;
  rc = nand_remap_init(&remap, &cfg);
  if (rc != NAND_COW_OK) {
    return rc;
  }
  rc = format ? nand_remap_format(&remap) : nand_remap_open(&remap);
  if (rc != NAND_COW_OK) {
    return rc;
  }
  return nand_lfs_mount_dist3(volume, &bd, 0U, TEST_BLOCKS, format);
}
