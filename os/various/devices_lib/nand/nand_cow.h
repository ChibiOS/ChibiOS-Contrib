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

#ifndef NAND_COW_H
#define NAND_COW_H

#include <stdint.h>

#define NAND_COW_ERASED_BLOCK UINT32_MAX
#define NAND_COW_NO_UPDATE    UINT32_MAX

#define NAND_COW_OK           0
#define NAND_COW_ERR_IO       (-1)
#define NAND_COW_ERR_INVAL    (-2)
#define NAND_COW_ERR_VERIFY   (-3)
#define NAND_COW_ERR_PROGRAM  (-4)
#define NAND_COW_ERR_SOURCE_BAD (-5)
#define NAND_COW_ERR_DEST_BAD   (-6)
#define NAND_COW_DEVICE_BAD     (-5)

typedef struct {
  void *ctx;
  uint32_t block_count;
  uint32_t pages_per_block;
  uint32_t page_size;
  int (*read_page)(void *ctx, uint32_t block, uint32_t page, uint8_t *data);
  int (*write_page)(void *ctx, uint32_t block, uint32_t page,
                    const uint8_t *data);
  int (*erase_block)(void *ctx, uint32_t block);
} nand_cow_device_t;

/*
 * Erase destination and copy the first page_count pages from source, replacing
 * update_page if requested. Pages at or beyond source_pages are logically
 * erased and are not read from the source. source_pages cannot exceed
 * page_count and must be zero for NAND_COW_ERASED_BLOCK, an erased source.
 * NAND_COW_NO_UPDATE means an exact copy. The two page_size scratch buffers
 * and update_data must not overlap. Programs every page in ascending order,
 * then verifies the whole copied range. Callbacks return zero,
 * NAND_COW_DEVICE_BAD for a confirmed bad block, or another nonzero value
 * for an I/O failure. Bad source and destination results are distinct.
 *
 * The caller must exclusively own an inactive, usable destination and ensure
 * pages outside the copied prefix are not needed. It must not publish the
 * destination unless this function succeeds. This function does not implement
 * allocation, persistent mapping, bad-block retirement or atomic publication.
 */
int nand_cow_copy(const nand_cow_device_t *dev, uint32_t source,
                  uint32_t source_pages, uint32_t destination,
                  uint32_t page_count,
                  uint32_t update_page, const uint8_t *update_data,
                  uint8_t *expected, uint8_t *actual);

#endif /* NAND_COW_H */
