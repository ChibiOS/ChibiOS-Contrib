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

#ifndef NAND_JOURNAL_H
#define NAND_JOURNAL_H

#include "nand_cow.h"

#define NAND_JOURNAL_MIN_SLOTS      4U
#define NAND_JOURNAL_MAX_SLOTS      128U
#define NAND_JOURNAL_DEVICE_CORRUPT (-7)
#define NAND_JOURNAL_ERR_CORRUPT    (-8)
#define NAND_JOURNAL_ERR_STATE      (-9)

typedef struct {
  const nand_cow_device_t *dev;
  uint32_t slots[NAND_JOURNAL_MAX_SLOTS];
  uint32_t slot_count;
  uint32_t volume_id;
  uint32_t payload_size;
  uint32_t record_size;
  uint8_t *payload;
  uint8_t *record;
  uint8_t *page;
  uint64_t generation;
  uint32_t active[2];
  uint32_t copies;
  uint8_t erased[(NAND_JOURNAL_MAX_SLOTS + 7U) / 8U];
  int ready;
} nand_journal_t;

/*
 * The slots must be distinct physical blocks reserved exclusively for this
 * journal. Updates rotate through them to distribute metadata erases.
 * Buffers must not overlap: payload_size bytes for payload,
 * record_capacity bytes for record, and one NAND page for page. The caller
 * must serialize all access. A read callback returns
 * NAND_JOURNAL_DEVICE_CORRUPT for uncorrectable/torn pages, and
 * NAND_COW_DEVICE_BAD for confirmed bad blocks. Other failures are I/O errors.
 *
 * Format erases every configured slot and must be requested explicitly. Open
 * fails closed if multiple slots are corrupt. A commit replaces the entire
 * payload and retires older snapshots before returning success. Slots erased
 * during this session can be reused without another erase, but no erase state
 * is trusted across open or reinitialization. After a failed format, prepare or
 * commit, reopen before using the journal; the new payload may already be
 * durable. After opening, call prepare successfully before recycling blocks
 * referenced by older snapshots. The payload is in the caller-supplied payload
 * buffer. This journal does not allocate data blocks; its caller must enforce
 * their lifetime rules.
 */
int nand_journal_init(nand_journal_t *j, const nand_cow_device_t *dev,
                      const uint32_t *slots, uint32_t slot_count,
                      uint32_t volume_id, uint32_t payload_size,
                      uint8_t *payload, uint8_t *record,
                      uint32_t record_capacity, uint8_t *page);
int nand_journal_format(nand_journal_t *j, const uint8_t *initial);
int nand_journal_open(nand_journal_t *j);
int nand_journal_prepare(nand_journal_t *j);
int nand_journal_commit(nand_journal_t *j, const uint8_t *payload);

#endif /* NAND_JOURNAL_H */
