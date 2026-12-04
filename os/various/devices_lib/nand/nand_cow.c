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

#include "nand_cow.h"

#include <stddef.h>
#include <string.h>

static int device_result(int rc, int bad_result) {

  if (rc == 0) {
    return NAND_COW_OK;
  }
  return rc == NAND_COW_DEVICE_BAD ? bad_result : NAND_COW_ERR_IO;
}

static int read_source(const nand_cow_device_t *dev, uint32_t source,
                       uint32_t source_pages, uint32_t page, uint8_t *data) {

  if (source == NAND_COW_ERASED_BLOCK || page >= source_pages) {
    memset(data, 0xff, dev->page_size);
    return NAND_COW_OK;
  }
  return device_result(dev->read_page(dev->ctx, source, page, data),
                       NAND_COW_ERR_SOURCE_BAD);
}

int nand_cow_copy(const nand_cow_device_t *dev, uint32_t source,
                  uint32_t source_pages, uint32_t destination,
                  uint32_t page_count,
                  uint32_t update_page, const uint8_t *update_data,
                  uint8_t *expected, uint8_t *actual) {
  uint32_t page;
  int rc;

  if (dev == NULL || dev->read_page == NULL || dev->write_page == NULL ||
      dev->erase_block == NULL || dev->page_size == 0U ||
      destination >= dev->block_count ||
      (source != NAND_COW_ERASED_BLOCK && source >= dev->block_count) ||
      source_pages > page_count ||
      (source == NAND_COW_ERASED_BLOCK && source_pages != 0U) ||
      source == destination || page_count == 0U ||
      page_count > dev->pages_per_block || expected == NULL || actual == NULL ||
      expected == actual || update_data == expected || update_data == actual ||
      (update_page != NAND_COW_NO_UPDATE &&
       (update_page >= page_count || update_data == NULL))) {
    return NAND_COW_ERR_INVAL;
  }

  if (update_page != NAND_COW_NO_UPDATE) {
    rc = read_source(dev, source, source_pages, update_page, expected);
    if (rc != NAND_COW_OK) {
      return rc;
    }
    for (uint32_t i = 0U; i < dev->page_size; i++) {
      if ((expected[i] & update_data[i]) != update_data[i]) {
        return NAND_COW_ERR_PROGRAM;
      }
    }
  }

  rc = device_result(dev->erase_block(dev->ctx, destination),
                     NAND_COW_ERR_DEST_BAD);
  if (rc != NAND_COW_OK) {
    return rc;
  }
  for (page = 0U; page < page_count; page++) {
    rc = read_source(dev, source, source_pages, page, expected);
    if (rc != NAND_COW_OK) {
      return rc;
    }
    if (page == update_page) {
      memcpy(expected, update_data, dev->page_size);
    }
    rc = device_result(dev->write_page(dev->ctx, destination, page, expected),
                       NAND_COW_ERR_DEST_BAD);
    if (rc != NAND_COW_OK) {
      return rc;
    }
  }
  for (page = 0U; page < page_count; page++) {
    rc = read_source(dev, source, source_pages, page, expected);
    if (rc != NAND_COW_OK) {
      return rc;
    }
    rc = device_result(dev->read_page(dev->ctx, destination, page, actual),
                       NAND_COW_ERR_DEST_BAD);
    if (rc != NAND_COW_OK) {
      return rc;
    }
    if (page == update_page) {
      memcpy(expected, update_data, dev->page_size);
    }
    if (memcmp(expected, actual, dev->page_size) != 0) {
      return NAND_COW_ERR_VERIFY;
    }
  }
  return NAND_COW_OK;
}
