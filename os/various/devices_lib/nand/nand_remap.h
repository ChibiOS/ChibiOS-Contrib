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

#ifndef NAND_REMAP_H
#define NAND_REMAP_H

#include "nand_journal.h"

#define NAND_REMAP_ERR_SPACE   (-10)
#define NAND_REMAP_ERR_STATE   (-11)
#define NAND_REMAP_ERR_CORRUPT (-12)

typedef struct {
  const nand_cow_device_t *dev;
  uint32_t first_block;
  uint32_t end_block;
  uint32_t logical_blocks;
  uint32_t copy_pages;
  const uint32_t *journal_slots;
  uint32_t journal_slot_count;
  uint32_t volume_id;
  /* Returns 0 for good, 1 for bad and a negative value on I/O failure. */
  int (*is_bad)(void *ctx, uint32_t block);
  uint8_t *current;
  uint8_t *next;
  uint32_t payload_capacity;
  uint8_t *used;
  uint32_t used_capacity;
  uint8_t *journal_record;
  uint32_t journal_record_capacity;
  uint8_t *journal_page;
  uint8_t *copy_expected;
  uint8_t *copy_actual;
} nand_remap_config_t;

typedef struct {
  nand_remap_config_t cfg;
  nand_journal_t journal;
  uint32_t bitmap_size;
  uint32_t bitmap_offset;
  uint32_t map_offset;
  uint32_t payload_size;
  int ready;
} nand_remap_t;

/*
 * Buffers must not overlap. The journal slots and data blocks are physical
 * blocks in [first_block, end_block), which must exclude the ROM boot area.
 * The slot list and geometry must be identical across boots. All operations
 * require external serialization and exclusive ownership of the partition.
 *
 * Format is destructive to the journal slots and initializes a new, empty
 * logical volume. Open never formats. A failed journal commit requires reopen:
 * the operation may already have taken effect. Journal-slot failure is
 * currently fail-closed, not automatically replaced. The current data block
 * has no permanent mirror, so an uncorrectable read can still lose data.
 * Each update copies through the highest page ever written in that logical
 * block since erase; this reduces early writes, not worst-case amplification.
 */
int nand_remap_init(nand_remap_t *r, const nand_remap_config_t *cfg);
int nand_remap_format(nand_remap_t *r);
int nand_remap_open(nand_remap_t *r);
int nand_remap_read(nand_remap_t *r, uint32_t block, uint32_t off,
                    uint8_t *data, uint32_t size);
int nand_remap_program(nand_remap_t *r, uint32_t block, uint32_t page,
                       const uint8_t *data);
int nand_remap_erase(nand_remap_t *r, uint32_t block);

#endif /* NAND_REMAP_H */
