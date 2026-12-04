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

#include "nand_remap.h"

#include <stddef.h>
#include <string.h>

#define REMAP_MAGIC   0x31504d52U
#define REMAP_VERSION 2U
#define REMAP_HEADER  36U

static void put32(uint8_t *p, uint32_t n) {
  p[0] = (uint8_t)n;
  p[1] = (uint8_t)(n >> 8);
  p[2] = (uint8_t)(n >> 16);
  p[3] = (uint8_t)(n >> 24);
}

static uint32_t get32(const uint8_t *p) {
  return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
         ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static int bit_get(const uint8_t *bits, uint32_t n) {
  return (bits[n / 8U] >> (n % 8U)) & 1U;
}

static void bit_set(uint8_t *bits, uint32_t n) {
  bits[n / 8U] |= (uint8_t)(1U << (n % 8U));
}

static int is_slot(const nand_remap_t *r, uint32_t block) {
  for (uint32_t i = 0U; i < r->cfg.journal_slot_count; i++) {
    if (r->journal.slots[i] == block) {
      return 1;
    }
  }
  return 0;
}

static uint32_t mapping(const nand_remap_t *r, uint32_t block) {
  return get32(r->cfg.current + r->map_offset + 8U * block);
}

static uint32_t mapped_pages(const nand_remap_t *r, uint32_t block) {
  return get32(r->cfg.current + r->map_offset + 8U * block + 4U);
}

static int rebuild_used(nand_remap_t *r) {
  uint32_t count = r->cfg.end_block - r->cfg.first_block;
  const uint8_t *p = r->cfg.current;

  if (get32(p) != REMAP_MAGIC || get32(p + 4U) != REMAP_VERSION ||
      get32(p + 8U) != r->cfg.first_block ||
      get32(p + 12U) != r->cfg.end_block ||
      get32(p + 16U) != r->cfg.logical_blocks ||
      get32(p + 20U) != r->cfg.copy_pages ||
      get32(p + 24U) != r->cfg.dev->page_size ||
      get32(p + 28U) != r->cfg.journal_slot_count ||
      get32(p + 32U) >= count) {
    return NAND_REMAP_ERR_CORRUPT;
  }
  for (uint32_t i = 0U; i < r->cfg.journal_slot_count; i++) {
    if (get32(p + REMAP_HEADER + i * 4U) != r->journal.slots[i]) {
      return NAND_REMAP_ERR_CORRUPT;
    }
  }
  memset(r->cfg.used, 0, r->bitmap_size);
  for (uint32_t i = 0U; i < r->cfg.logical_blocks; i++) {
    uint32_t block = mapping(r, i);
    uint32_t pages = mapped_pages(r, i);
    uint32_t index;

    if (block == NAND_COW_ERASED_BLOCK) {
      if (pages != 0U) {
        return NAND_REMAP_ERR_CORRUPT;
      }
      continue;
    }
    if (pages == 0U || pages > r->cfg.copy_pages ||
        block < r->cfg.first_block || block >= r->cfg.end_block ||
        is_slot(r, block)) {
      return NAND_REMAP_ERR_CORRUPT;
    }
    index = block - r->cfg.first_block;
    if (bit_get(r->cfg.used, index) ||
        bit_get(p + r->bitmap_offset, index)) {
      return NAND_REMAP_ERR_CORRUPT;
    }
    bit_set(r->cfg.used, index);
  }
  return NAND_COW_OK;
}

int nand_remap_init(nand_remap_t *r, const nand_remap_config_t *cfg) {
  uint32_t count, bitmap_size, slot_bytes, map_bytes, payload_size;
  int rc;

  if (r == NULL || cfg == NULL || cfg->dev == NULL ||
      cfg->dev->page_size == 0U || cfg->first_block >= cfg->end_block ||
      cfg->end_block > cfg->dev->block_count || cfg->logical_blocks == 0U ||
      cfg->copy_pages == 0U || cfg->copy_pages > cfg->dev->pages_per_block ||
      cfg->copy_pages > UINT32_MAX / cfg->dev->page_size ||
      cfg->journal_slots == NULL ||
      cfg->journal_slot_count < NAND_JOURNAL_MIN_SLOTS ||
      cfg->journal_slot_count > NAND_JOURNAL_MAX_SLOTS ||
      cfg->is_bad == NULL || cfg->current == NULL || cfg->next == NULL ||
      cfg->used == NULL || cfg->journal_record == NULL ||
      cfg->journal_page == NULL || cfg->copy_expected == NULL ||
      cfg->copy_actual == NULL || cfg->current == cfg->next ||
      cfg->copy_expected == cfg->copy_actual) {
    return NAND_COW_ERR_INVAL;
  }
  count = cfg->end_block - cfg->first_block;
  bitmap_size = count / 8U + (count % 8U != 0U);
  slot_bytes = cfg->journal_slot_count * 4U;
  if (cfg->logical_blocks > UINT32_MAX / 8U ||
      bitmap_size > UINT32_MAX - REMAP_HEADER - slot_bytes) {
    return NAND_COW_ERR_INVAL;
  }
  map_bytes = cfg->logical_blocks * 8U;
  payload_size = REMAP_HEADER + slot_bytes + bitmap_size;
  if (map_bytes > UINT32_MAX - payload_size ||
      cfg->used_capacity < bitmap_size) {
    return NAND_COW_ERR_INVAL;
  }
  payload_size += map_bytes;
  if (cfg->payload_capacity < payload_size) {
    return NAND_COW_ERR_INVAL;
  }
  for (uint32_t i = 0U; i < cfg->journal_slot_count; i++) {
    if (cfg->journal_slots[i] < cfg->first_block ||
        cfg->journal_slots[i] >= cfg->end_block) {
      return NAND_COW_ERR_INVAL;
    }
  }
  memset(r, 0, sizeof(*r));
  r->cfg = *cfg;
  r->bitmap_size = bitmap_size;
  r->bitmap_offset = REMAP_HEADER + slot_bytes;
  r->map_offset = r->bitmap_offset + bitmap_size;
  r->payload_size = payload_size;
  rc = nand_journal_init(&r->journal, cfg->dev, cfg->journal_slots,
                         cfg->journal_slot_count, cfg->volume_id,
                         payload_size, cfg->current, cfg->journal_record,
                         cfg->journal_record_capacity, cfg->journal_page);
  return rc;
}

int nand_remap_format(nand_remap_t *r) {
  uint32_t good = 0U;
  uint8_t *p;
  int rc;

  if (r == NULL || r->cfg.dev == NULL) {
    return NAND_COW_ERR_INVAL;
  }
  r->ready = 0;
  for (uint32_t b = r->cfg.first_block; b < r->cfg.end_block; b++) {
    rc = r->cfg.is_bad(r->cfg.dev->ctx, b);
    if (rc < 0 || rc > 1) {
      return NAND_COW_ERR_IO;
    }
    if (is_slot(r, b)) {
      if (rc != 0) {
        return NAND_COW_ERR_DEST_BAD;
      }
    }
    else if (rc == 0) {
      good++;
    }
  }
  if (good < r->cfg.logical_blocks || good - r->cfg.logical_blocks < 2U) {
    return NAND_REMAP_ERR_SPACE;
  }
  p = r->cfg.current;
  memset(p, 0, r->payload_size);
  put32(p, REMAP_MAGIC);
  put32(p + 4U, REMAP_VERSION);
  put32(p + 8U, r->cfg.first_block);
  put32(p + 12U, r->cfg.end_block);
  put32(p + 16U, r->cfg.logical_blocks);
  put32(p + 20U, r->cfg.copy_pages);
  put32(p + 24U, r->cfg.dev->page_size);
  put32(p + 28U, r->cfg.journal_slot_count);
  put32(p + 32U, 0U);
  for (uint32_t i = 0U; i < r->cfg.journal_slot_count; i++) {
    put32(p + REMAP_HEADER + i * 4U, r->journal.slots[i]);
  }
  for (uint32_t i = 0U; i < r->cfg.logical_blocks; i++) {
    put32(p + r->map_offset + i * 8U, NAND_COW_ERASED_BLOCK);
  }
  rc = nand_journal_format(&r->journal, p);
  if (rc != NAND_COW_OK) {
    return rc;
  }
  rc = rebuild_used(r);
  if (rc == NAND_COW_OK) {
    r->ready = 1;
  }
  return rc;
}

int nand_remap_open(nand_remap_t *r) {
  int rc;

  if (r == NULL || r->cfg.dev == NULL) {
    return NAND_COW_ERR_INVAL;
  }
  r->ready = 0;
  rc = nand_journal_open(&r->journal);
  if (rc == NAND_COW_OK) {
    rc = rebuild_used(r);
  }
  if (rc == NAND_COW_OK) {
    rc = nand_journal_prepare(&r->journal);
  }
  if (rc == NAND_COW_OK) {
    r->ready = 1;
  }
  return rc;
}

int nand_remap_read(nand_remap_t *r, uint32_t block, uint32_t off,
                    uint8_t *data, uint32_t size) {
  uint32_t physical, capacity;

  if (r == NULL || !r->ready) {
    return NAND_REMAP_ERR_STATE;
  }
  capacity = r->cfg.copy_pages * r->cfg.dev->page_size;
  if (block >= r->cfg.logical_blocks || off > capacity ||
      size > capacity - off || (size != 0U && data == NULL)) {
    return NAND_COW_ERR_INVAL;
  }
  physical = mapping(r, block);
  while (size != 0U) {
    uint32_t page = off / r->cfg.dev->page_size;
    uint32_t page_offset = off % r->cfg.dev->page_size;
    uint32_t chunk = r->cfg.dev->page_size - page_offset;
    int rc;

    if (chunk > size) {
      chunk = size;
    }
    if (physical == NAND_COW_ERASED_BLOCK || page >= mapped_pages(r, block)) {
      memset(data, 0xff, chunk);
    }
    else {
      rc = r->cfg.dev->read_page(r->cfg.dev->ctx, physical, page,
                                 r->cfg.copy_actual);
      if (rc != 0) {
        return rc == NAND_COW_DEVICE_BAD ?
               NAND_COW_ERR_SOURCE_BAD : NAND_COW_ERR_IO;
      }
      memcpy(data, r->cfg.copy_actual + page_offset, chunk);
    }
    data += chunk;
    off += chunk;
    size -= chunk;
  }
  return NAND_COW_OK;
}

static int commit_payload(nand_remap_t *r) {
  int rc = nand_journal_commit(&r->journal, r->cfg.next);

  if (rc != NAND_COW_OK) {
    r->ready = 0;
    return rc;
  }
  rc = rebuild_used(r);
  if (rc != NAND_COW_OK) {
    r->ready = 0;
  }
  return rc;
}

int nand_remap_program(nand_remap_t *r, uint32_t block, uint32_t page,
                       const uint8_t *data) {
  uint32_t count, cursor, source, source_pages, copy_pages;

  if (r == NULL || !r->ready) {
    return NAND_REMAP_ERR_STATE;
  }
  if (block >= r->cfg.logical_blocks || page >= r->cfg.copy_pages ||
      data == NULL) {
    return NAND_COW_ERR_INVAL;
  }
  count = r->cfg.end_block - r->cfg.first_block;
  cursor = get32(r->cfg.current + 32U);
  source = mapping(r, block);
  source_pages = mapped_pages(r, block);
  copy_pages = page + 1U;
  if (copy_pages < source_pages) {
    copy_pages = source_pages;
  }
  for (uint32_t i = 0U; i < count; i++) {
    uint32_t index = i >= count - cursor ? i - (count - cursor) : cursor + i;
    uint32_t dest = r->cfg.first_block + index;
    int rc;

    if (is_slot(r, dest) || bit_get(r->cfg.used, index) ||
        bit_get(r->cfg.current + r->bitmap_offset, index)) {
      continue;
    }
    rc = r->cfg.is_bad(r->cfg.dev->ctx, dest);
    if (rc < 0 || rc > 1) {
      return NAND_COW_ERR_IO;
    }
    if (rc == 1) {
      continue;
    }
    rc = nand_cow_copy(r->cfg.dev, source, source_pages, dest, copy_pages,
                       page, data, r->cfg.copy_expected, r->cfg.copy_actual);
    if (rc == NAND_COW_ERR_DEST_BAD) {
      memcpy(r->cfg.next, r->cfg.current, r->payload_size);
      bit_set(r->cfg.next + r->bitmap_offset, index);
      put32(r->cfg.next + 32U, (index + 1U) % count);
      rc = commit_payload(r);
      if (rc != NAND_COW_OK) {
        return rc;
      }
      continue;
    }
    if (rc != NAND_COW_OK) {
      return rc;
    }
    memcpy(r->cfg.next, r->cfg.current, r->payload_size);
    put32(r->cfg.next + r->map_offset + 8U * block, dest);
    put32(r->cfg.next + r->map_offset + 8U * block + 4U, copy_pages);
    put32(r->cfg.next + 32U, (index + 1U) % count);
    return commit_payload(r);
  }
  return NAND_REMAP_ERR_SPACE;
}

int nand_remap_erase(nand_remap_t *r, uint32_t block) {
  if (r == NULL || !r->ready) {
    return NAND_REMAP_ERR_STATE;
  }
  if (block >= r->cfg.logical_blocks) {
    return NAND_COW_ERR_INVAL;
  }
  if (mapping(r, block) == NAND_COW_ERASED_BLOCK) {
    return NAND_COW_OK;
  }
  memcpy(r->cfg.next, r->cfg.current, r->payload_size);
  put32(r->cfg.next + r->map_offset + 8U * block, NAND_COW_ERASED_BLOCK);
  put32(r->cfg.next + r->map_offset + 8U * block + 4U, 0U);
  return commit_payload(r);
}
