/*
    ChibiOS - Copyright (C) 2026 Xael South.

    Licensed under the Apache License, Version 2.0 (the "License");
    you may not use this file except in compliance with the License.
    You may obtain a copy of the License at

        http://www.apache.org/licenses/LICENSE-2.0
*/

#include "nand_dhara.h"
#include "dhara_bindings.h"
#include "chprintf.h"
#include "nand_dist3.h"

#include <string.h>

#define FIRST_BLOCK       8128U
#define PHYSICAL_BLOCKS   64U
#define PAGES_PER_BLOCK   128U
#define DHARA_PAGES_PER_BLOCK 64U
#define PAGE_SIZE         NAND_DHARA_SECTOR_SIZE
#define GC_RATIO          4U

static const struct dhara_nand chip = {
  .log2_page_size = 12U,
  .log2_ppb = 6U,
  .num_blocks = PHYSICAL_BLOCKS,
};
static IMX23NANDDriver *driver;
static dhara_bindings_t binding;
static uint8_t journal_page[PAGE_SIZE], copy_page[PAGE_SIZE];
static int device_error;

static bool supported(const IMX23NANDDriver *nand) {
  static const uint8_t id[] = {0xecU, 0xd7U, 0xd5U, 0x29U, 0x38U, 0x41U};

  return nand != NULL && nand->ready && nand->geo.id_len >= sizeof(id) &&
         memcmp(nand->geo.id, id, sizeof(id)) == 0 &&
         nand->geo.blocks == FIRST_BLOCK + PHYSICAL_BLOCKS &&
         nand->geo.pages_per_block == PAGES_PER_BLOCK &&
         nand->geo.page_size == PAGE_SIZE;
}

static int invalid_device(const struct dhara_nand *n, uint32_t block) {
  if (n != &chip || driver == NULL || !driver->ready ||
      block >= PHYSICAL_BLOCKS) {
    device_error = IMX23_NAND_ERR_PARAM;
    return 1;
  }
  return 0;
}

int dhara_nand_is_bad(const struct dhara_nand *n, dhara_block_t block) {
  return invalid_device(n, block) || device_error != 0 ||
         imx23_nand_is_bad(driver, FIRST_BLOCK + block);
}

void dhara_nand_mark_bad(const struct dhara_nand *n, dhara_block_t block) {
  int rc;

  if (invalid_device(n, block) || device_error != 0) {
    return;
  }
  rc = imx23_nand_mark_bad(driver, FIRST_BLOCK + block);
  if (rc != IMX23_NAND_OK) {
    device_error = rc;
  }
}

static int io_result(int rc, int bad_code, dhara_error_t *err) {
  if (rc == IMX23_NAND_OK && device_error == 0) {
    return 0;
  }
  if (rc == bad_code && device_error == 0) {
    dhara_set_error(err, DHARA_E_BAD_BLOCK);
  }
  else {
    if (device_error == 0) {
      device_error = rc;
    }
    dhara_set_error(err, rc == IMX23_NAND_ERR_ECC ? DHARA_E_ECC :
                                                    DHARA_E_CORRUPT_MAP);
  }
  return -1;
}

int dhara_nand_erase(const struct dhara_nand *n, dhara_block_t block,
                     dhara_error_t *err) {
  if (invalid_device(n, block) || device_error != 0) {
    dhara_set_error(err, DHARA_E_CORRUPT_MAP);
    return -1;
  }
  return io_result(imx23_nand_erase_block(driver, FIRST_BLOCK + block),
                   IMX23_NAND_ERR_ERASE, err);
}

int dhara_nand_prog(const struct dhara_nand *n, dhara_page_t page,
                    const uint8_t *data, dhara_error_t *err) {
  uint32_t block = page / DHARA_PAGES_PER_BLOCK;

  if (invalid_device(n, block) || device_error != 0 || data == NULL) {
    dhara_set_error(err, DHARA_E_CORRUPT_MAP);
    return -1;
  }
  return io_result(imx23_nand_pwrite_page(driver, FIRST_BLOCK + block,
                                          nand_dist3_page(page % DHARA_PAGES_PER_BLOCK),
                                          data),
                   IMX23_NAND_ERR_PROG, err);
}

int dhara_nand_is_free(const struct dhara_nand *n, dhara_page_t page) {
  (void)invalid_device(n, page / DHARA_PAGES_PER_BLOCK);
  /* An apparently erased page may have been attempted before power loss. */
  return 0;
}

int dhara_nand_read(const struct dhara_nand *n, dhara_page_t page,
                    size_t offset, size_t length, uint8_t *data,
                    dhara_error_t *err) {
  uint32_t block = page / DHARA_PAGES_PER_BLOCK;
  int rc;

  if (invalid_device(n, block) || device_error != 0 || offset > PAGE_SIZE ||
      length > PAGE_SIZE - offset || (length != 0U && data == NULL)) {
    if (device_error == 0) {
      device_error = IMX23_NAND_ERR_PARAM;
    }
    dhara_set_error(err, DHARA_E_CORRUPT_MAP);
    return -1;
  }
  rc = imx23_nand_pread(driver, FIRST_BLOCK + block,
                         nand_dist3_page(page % DHARA_PAGES_PER_BLOCK) *
                         PAGE_SIZE + offset,
                         data, length);
  return io_result(rc, 0, err);
}

int dhara_nand_copy(const struct dhara_nand *n, dhara_page_t source,
                    dhara_page_t destination, dhara_error_t *err) {
  if (dhara_nand_read(n, source, 0U, PAGE_SIZE, copy_page, err) != 0) {
    return -1;
  }
  return dhara_nand_prog(n, destination, copy_page, err);
}

static bool device_ok(void *ctx) {
  (void)ctx;
  return device_error == 0;
}

bool nand_dhara_ready(void) {
  return binding.ready;
}

dhara_bindings_t *nand_dhara_binding(void) {
  return &binding;
}

int nand_dhara_sync(void) {
  return dhara_bindings_sync(&binding);
}

void nand_dhara_close(void) {
  dhara_bindings_close(&binding);
}

int nand_dhara_open(BaseSequentialStream *chp, IMX23NANDDriver *nand,
                         bool format) {
  dhara_error_t err = DHARA_E_NONE;
  int rc;

  if (chp == NULL || binding.ready || !supported(nand)) {
    return IMX23_NAND_ERR_PARAM;
  }
  driver = nand;
  device_error = 0;
  if (format) {
    for (uint32_t block = 0U; block < PHYSICAL_BLOCKS; block++) {
      if (!imx23_nand_is_bad(driver, FIRST_BLOCK + block)) {
        rc = imx23_nand_erase_block(driver, FIRST_BLOCK + block);
        if (rc != IMX23_NAND_OK) {
          return rc;
        }
      }
    }
  }
  rc = dhara_bindings_open(&binding, &chip, journal_page, GC_RATIO,
                           NAND_DHARA_SECTOR_COUNT, format, device_ok, NULL,
                           &err);
  if (rc != 0) {
    chprintf(chp, "dhara open failed: %d, device %d (or insufficient capacity)\r\n",
             (int)err, device_error);
    return -1;
  }
  chprintf(chp, "dhara: capacity %lu sectors, FatFs %lu sectors\r\n",
           (unsigned long)dhara_map_capacity(&binding.map),
           (unsigned long)NAND_DHARA_SECTOR_COUNT);
  return 0;
}
