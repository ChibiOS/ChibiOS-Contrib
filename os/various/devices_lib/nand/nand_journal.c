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

#include "nand_journal.h"

#include <stddef.h>
#include <string.h>

#define JOURNAL_MAGIC   0x314a4e43U
#define JOURNAL_VERSION 1U
#define JOURNAL_COMMIT  0x31544d43U
#define JOURNAL_HEADER  32U
#define JOURNAL_TRAILER 8U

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

static uint32_t checksum(const uint8_t *p, uint32_t size) {
  uint32_t crc = 0xffffffffU;

  while (size-- > 0U) {
    crc ^= *p++;
    for (unsigned i = 0U; i < 8U; i++) {
      crc = (crc >> 1) ^ (0xedb88320U & (0U - (crc & 1U)));
    }
  }
  return ~crc;
}

static void make_record(nand_journal_t *j, uint64_t generation,
                        uint32_t first, uint32_t second,
                        const uint8_t *payload) {
  uint32_t end = JOURNAL_HEADER + j->payload_size;

  memset(j->record, 0xff, j->record_size);
  put32(j->record, JOURNAL_MAGIC);
  put32(j->record + 4U, JOURNAL_VERSION);
  put32(j->record + 8U, (uint32_t)generation);
  put32(j->record + 12U, (uint32_t)(generation >> 32));
  put32(j->record + 16U, j->payload_size);
  put32(j->record + 20U, first);
  put32(j->record + 24U, second);
  put32(j->record + 28U, j->volume_id);
  memcpy(j->record + JOURNAL_HEADER, payload, j->payload_size);
  put32(j->record + end, checksum(j->record, end));
  put32(j->record + end + 4U, JOURNAL_COMMIT);
}

static uint32_t slot_index(const nand_journal_t *j, uint32_t slot) {
  for (uint32_t i = 0U; i < j->slot_count; i++) {
    if (j->slots[i] == slot) {
      return i;
    }
  }
  return UINT32_MAX;
}

static int erase_slot(nand_journal_t *j, uint32_t index) {
  uint8_t bit = (uint8_t)(1U << (index % 8U));
  int rc;

  j->erased[index / 8U] &= (uint8_t)~bit;
  rc = j->dev->erase_block(j->dev->ctx, j->slots[index]);
  if (rc != 0) {
    return rc == NAND_COW_DEVICE_BAD ? NAND_COW_ERR_DEST_BAD : NAND_COW_ERR_IO;
  }
  j->erased[index / 8U] |= bit;
  return NAND_COW_OK;
}

static int write_record(nand_journal_t *j, uint32_t slot) {
  uint32_t pages = j->record_size / j->dev->page_size;
  uint32_t index = slot_index(j, slot);
  uint8_t bit;
  int rc;

  if (index == UINT32_MAX) {
    return NAND_COW_ERR_INVAL;
  }
  bit = (uint8_t)(1U << (index % 8U));
  if ((j->erased[index / 8U] & bit) == 0U) {
    rc = erase_slot(j, index);
    if (rc != NAND_COW_OK) {
      return rc;
    }
  }
  j->erased[index / 8U] &= (uint8_t)~bit;
  for (uint32_t p = 0U; p < pages; p++) {
    rc = j->dev->write_page(j->dev->ctx, slot, p,
                            j->record + p * j->dev->page_size);
    if (rc != 0) {
      return rc == NAND_COW_DEVICE_BAD ? NAND_COW_ERR_DEST_BAD : NAND_COW_ERR_IO;
    }
  }
  for (uint32_t p = 0U; p < pages; p++) {
    rc = j->dev->read_page(j->dev->ctx, slot, p, j->page);
    if (rc != 0) {
      return rc == NAND_COW_DEVICE_BAD ? NAND_COW_ERR_DEST_BAD : NAND_COW_ERR_IO;
    }
    if (memcmp(j->page, j->record + p * j->dev->page_size,
               j->dev->page_size) != 0) {
      return NAND_COW_ERR_VERIFY;
    }
  }
  return NAND_COW_OK;
}

static int read_record(nand_journal_t *j, uint32_t slot) {
  uint32_t pages = j->record_size / j->dev->page_size;
  uint32_t end = JOURNAL_HEADER + j->payload_size;

  for (uint32_t p = 0U; p < pages; p++) {
    int rc = j->dev->read_page(j->dev->ctx, slot, p,
                               j->record + p * j->dev->page_size);
    if (rc == NAND_JOURNAL_DEVICE_CORRUPT) {
      return NAND_JOURNAL_ERR_CORRUPT;
    }
    if (rc != 0) {
      return NAND_COW_ERR_IO;
    }
  }
  if (get32(j->record) == 0xffffffffU) {
    for (uint32_t i = 0U; i < j->record_size; i++) {
      if (j->record[i] != 0xffU) {
        return NAND_JOURNAL_ERR_CORRUPT;
      }
    }
    return 1;
  }
  if (get32(j->record) != JOURNAL_MAGIC ||
      get32(j->record + 4U) != JOURNAL_VERSION ||
      get32(j->record + 16U) != j->payload_size ||
      get32(j->record + 28U) != j->volume_id ||
      get32(j->record + end + 4U) != JOURNAL_COMMIT ||
      get32(j->record + end) != checksum(j->record, end)) {
    return NAND_JOURNAL_ERR_CORRUPT;
  }
  return NAND_COW_OK;
}

int nand_journal_init(nand_journal_t *j, const nand_cow_device_t *dev,
                      const uint32_t *slots, uint32_t slot_count,
                      uint32_t volume_id, uint32_t payload_size,
                      uint8_t *payload, uint8_t *record,
                      uint32_t record_capacity, uint8_t *page) {
  uint32_t raw, pages;

  if (j == NULL || dev == NULL || slots == NULL || payload == NULL ||
      record == NULL || page == NULL || payload == record || payload == page ||
      record == page || slot_count < NAND_JOURNAL_MIN_SLOTS ||
      slot_count > NAND_JOURNAL_MAX_SLOTS || dev->read_page == NULL ||
      dev->write_page == NULL ||
      dev->erase_block == NULL || dev->page_size < JOURNAL_HEADER ||
      payload_size == 0U || payload_size > UINT32_MAX - JOURNAL_HEADER -
      JOURNAL_TRAILER) {
    return NAND_COW_ERR_INVAL;
  }
  raw = JOURNAL_HEADER + payload_size + JOURNAL_TRAILER;
  pages = raw / dev->page_size + (raw % dev->page_size != 0U);
  if (pages > dev->pages_per_block ||
      pages > UINT32_MAX / dev->page_size ||
      record_capacity < pages * dev->page_size) {
    return NAND_COW_ERR_INVAL;
  }
  for (uint32_t i = 0U; i < slot_count; i++) {
    if (slots[i] >= dev->block_count) {
      return NAND_COW_ERR_INVAL;
    }
    for (uint32_t k = 0U; k < i; k++) {
      if (slots[i] == slots[k]) {
        return NAND_COW_ERR_INVAL;
      }
    }
  }
  memset(j, 0, sizeof(*j));
  j->dev = dev;
  memcpy(j->slots, slots, slot_count * sizeof(*slots));
  j->slot_count = slot_count;
  j->volume_id = volume_id;
  j->payload_size = payload_size;
  j->record_size = pages * dev->page_size;
  j->payload = payload;
  j->record = record;
  j->page = page;
  return NAND_COW_OK;
}

int nand_journal_format(nand_journal_t *j, const uint8_t *initial) {
  int rc;

  if (j == NULL || j->dev == NULL || initial == NULL ||
      initial == j->record || initial == j->page) {
    return NAND_COW_ERR_INVAL;
  }
  j->ready = 0;
  memset(j->erased, 0, sizeof(j->erased));
  for (uint32_t i = 0U; i < j->slot_count; i++) {
    rc = erase_slot(j, i);
    if (rc != NAND_COW_OK) {
      return rc;
    }
  }
  make_record(j, 1U, j->slots[0], j->slots[1], initial);
  rc = write_record(j, j->slots[0]);
  if (rc == NAND_COW_OK) {
    rc = write_record(j, j->slots[1]);
  }
  if (rc != NAND_COW_OK) {
    return rc;
  }
  memmove(j->payload, initial, j->payload_size);
  j->generation = 1U;
  j->active[0] = j->slots[0];
  j->active[1] = j->slots[1];
  j->copies = 3U;
  j->ready = 1;
  return NAND_COW_OK;
}

int nand_journal_open(nand_journal_t *j) {
  uint64_t best = 0U;
  uint32_t bad = 0U, copies = 0U, first = 0U, second = 0U;

  if (j == NULL || j->dev == NULL) {
    return NAND_COW_ERR_INVAL;
  }
  j->ready = 0;
  memset(j->erased, 0, sizeof(j->erased));
  for (uint32_t i = 0U; i < j->slot_count; i++) {
    uint32_t a, b, copy;
    uint64_t generation;
    int rc = read_record(j, j->slots[i]);

    if (rc == 1) {
      continue;
    }
    if (rc == NAND_JOURNAL_ERR_CORRUPT) {
      bad++;
      continue;
    }
    if (rc != NAND_COW_OK) {
      return rc;
    }
    generation = (uint64_t)get32(j->record + 8U) |
                 ((uint64_t)get32(j->record + 12U) << 32);
    a = get32(j->record + 20U);
    b = get32(j->record + 24U);
    if (generation == 0U || a == b ||
        (j->slots[i] != a && j->slots[i] != b)) {
      bad++;
      continue;
    }
    copy = j->slots[i] == a ? 1U : 2U;
    if (generation > best) {
      best = generation;
      first = a;
      second = b;
      copies = copy;
      memcpy(j->payload, j->record + JOURNAL_HEADER, j->payload_size);
    }
    else if (generation == best) {
      if (first != a || second != b ||
          memcmp(j->payload, j->record + JOURNAL_HEADER, j->payload_size) != 0) {
        return NAND_JOURNAL_ERR_CORRUPT;
      }
      copies |= copy;
    }
  }
  if (best == 0U || bad > 1U) {
    return NAND_JOURNAL_ERR_CORRUPT;
  }
  /* A record must name two of the configured slots. */
  {
    unsigned found = 0U;
    for (uint32_t i = 0U; i < j->slot_count; i++) {
      if (j->slots[i] == first || j->slots[i] == second) {
        found++;
      }
    }
    if (found != 2U) {
      return NAND_JOURNAL_ERR_CORRUPT;
    }
  }
  j->generation = best;
  j->active[0] = first;
  j->active[1] = second;
  j->copies = copies;
  j->ready = 1;
  return NAND_COW_OK;
}

int nand_journal_prepare(nand_journal_t *j) {
  int rc;

  if (j == NULL || !j->ready) {
    return NAND_JOURNAL_ERR_STATE;
  }
  if (j->copies != 3U) {
    uint32_t missing = j->copies == 1U ? j->active[1] : j->active[0];
    make_record(j, j->generation, j->active[0], j->active[1], j->payload);
    rc = write_record(j, missing);
    if (rc != NAND_COW_OK) {
      j->ready = 0;
      return rc;
    }
    j->copies = 3U;
  }
  for (uint32_t i = 0U; i < j->slot_count; i++) {
    uint32_t slot = j->slots[i];

    if (slot == j->active[0] || slot == j->active[1]) {
      continue;
    }
    rc = read_record(j, slot);
    if (rc == 1) {
      continue;
    }
    if (rc == NAND_COW_OK) {
      uint64_t generation = (uint64_t)get32(j->record + 8U) |
                            ((uint64_t)get32(j->record + 12U) << 32);
      if (generation >= j->generation) {
        j->ready = 0;
        return NAND_JOURNAL_ERR_CORRUPT;
      }
    }
    else if (rc != NAND_JOURNAL_ERR_CORRUPT) {
      j->ready = 0;
      return rc;
    }
    rc = erase_slot(j, i);
    if (rc != NAND_COW_OK) {
      j->ready = 0;
      return rc;
    }
  }
  return NAND_COW_OK;
}

int nand_journal_commit(nand_journal_t *j, const uint8_t *payload) {
  uint32_t next[2], n = 0U, cursor = 0U;
  int rc;

  if (j == NULL || !j->ready) {
    return NAND_JOURNAL_ERR_STATE;
  }
  if (payload == NULL || payload == j->payload || payload == j->record ||
      payload == j->page || j->generation == UINT64_MAX) {
    return NAND_COW_ERR_INVAL;
  }
  rc = nand_journal_prepare(j);
  if (rc != NAND_COW_OK) {
    return rc;
  }
  for (uint32_t i = 0U; i < j->slot_count; i++) {
    if (j->slots[i] == j->active[1]) {
      cursor = (i + 1U) % j->slot_count;
      break;
    }
  }
  for (uint32_t i = 0U; i < j->slot_count && n < 2U; i++) {
    uint32_t slot = j->slots[(cursor + i) % j->slot_count];
    if (slot != j->active[0] && slot != j->active[1]) {
      next[n++] = slot;
    }
  }
  if (n != 2U) {
    j->ready = 0;
    return NAND_JOURNAL_ERR_CORRUPT;
  }
  make_record(j, j->generation + 1U, next[0], next[1], payload);
  rc = write_record(j, next[0]);
  if (rc == NAND_COW_OK) {
    rc = write_record(j, next[1]);
  }
  if (rc != NAND_COW_OK) {
    j->ready = 0;
    return rc;
  }
  memcpy(j->payload, payload, j->payload_size);
  j->generation++;
  j->active[0] = next[0];
  j->active[1] = next[1];
  j->copies = 3U;
  return nand_journal_prepare(j);
}
