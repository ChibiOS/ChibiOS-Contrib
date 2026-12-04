#include <assert.h>
#include <setjmp.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "nand_journal.h"

#define BLOCKS 10U
#ifndef PAGE_SIZE
#define PAGE_SIZE 64U
#endif
#ifndef PAGES
#define PAGES 8U
#endif
#ifndef PAYLOAD_SIZE
#define PAYLOAD_SIZE 70U
#endif
#define RECORD_SIZE (((40U + PAYLOAD_SIZE + PAGE_SIZE - 1U) / PAGE_SIZE) * PAGE_SIZE)
#define RECORD_PAGES (RECORD_SIZE / PAGE_SIZE)

static uint8_t flash[BLOCKS][PAGES][PAGE_SIZE];
static uint8_t snapshot[BLOCKS][PAGES][PAGE_SIZE];
static uint8_t repair_snapshot[BLOCKS][PAGES][PAGE_SIZE];
static uint32_t next_page[BLOCKS], snapshot_next[BLOCKS];
static uint32_t repair_next[BLOCKS];
static uint8_t payload[PAYLOAD_SIZE], old_value[PAYLOAD_SIZE];
static uint8_t new_value[PAYLOAD_SIZE], last_value[PAYLOAD_SIZE];
static uint8_t record[RECORD_SIZE], page_buffer[PAGE_SIZE];
static nand_journal_t journal;
static unsigned mutations, cut_at, fail_at;
static unsigned erases;
static bool cut_after;
static bool corrupt_written_pair;
static int fail_read_block = -1;
static int read_error;
static jmp_buf cut;
static const uint32_t slots[] = {1U, 2U, 3U, 4U, 5U, 6U};

static int read_page(void *ctx, uint32_t block, uint32_t page, uint8_t *data) {
  (void)ctx;
  assert(block < BLOCKS && page < PAGES);
  if ((int)block == fail_read_block) {
    return read_error;
  }
  memcpy(data, flash[block][page], PAGE_SIZE);
  return 0;
}

static int write_page(void *ctx, uint32_t block, uint32_t page,
                      const uint8_t *data) {
  bool interrupted;
  (void)ctx;
  assert(block >= 1U && block <= 6U && page == next_page[block]++);
  interrupted = ++mutations == cut_at;
  if (interrupted && !cut_after) {
    memcpy(flash[block][page], data, PAGE_SIZE / 2U);
    if (page != 0U) {
      flash[block][page - 1U][0] = 0U;
    }
    longjmp(cut, 1);
  }
  if (mutations == fail_at) {
    return NAND_COW_DEVICE_BAD;
  }
  for (uint32_t i = 0U; i < PAGE_SIZE; i++) {
    assert((flash[block][page][i] & data[i]) == data[i]);
    flash[block][page][i] &= data[i];
  }
  if (corrupt_written_pair && page == RECORD_PAGES - 1U && page != 0U) {
    flash[block][0][0] = 0U;
  }
  if (interrupted) {
    longjmp(cut, 1);
  }
  return 0;
}

static int erase_block(void *ctx, uint32_t block) {
  bool interrupted;
  (void)ctx;
  assert(block >= 1U && block <= 6U);
  erases++;
  interrupted = ++mutations == cut_at;
  if (interrupted && !cut_after) {
    memset(flash[block][0], 0xff, PAGE_SIZE / 2U);
    longjmp(cut, 1);
  }
  if (mutations == fail_at) {
    return NAND_COW_DEVICE_BAD;
  }
  memset(flash[block], 0xff, sizeof(flash[block]));
  next_page[block] = 0U;
  if (interrupted) {
    longjmp(cut, 1);
  }
  return 0;
}

static const nand_cow_device_t device = {
  .block_count = BLOCKS,
  .pages_per_block = PAGES,
  .page_size = PAGE_SIZE,
  .read_page = read_page,
  .write_page = write_page,
  .erase_block = erase_block,
};

static void attach(void) {
  assert(nand_journal_init(&journal, &device, slots, 6U, 0x12345678U,
                           PAYLOAD_SIZE, payload, record, sizeof(record),
                           page_buffer) == NAND_COW_OK);
}

static void restore(void) {
  memcpy(flash, snapshot, sizeof(flash));
  memcpy(next_page, snapshot_next, sizeof(next_page));
  mutations = cut_at = fail_at = 0U;
  cut_after = false;
  corrupt_written_pair = false;
  fail_read_block = -1;
  attach();
  assert(nand_journal_open(&journal) == NAND_COW_OK);
  assert(memcmp(payload, old_value, PAYLOAD_SIZE) == 0);
}

int main(void) {
  static nand_journal_t running_snapshot;
  static unsigned running_mutations;

  memset(flash, 0xff, sizeof(flash));
  memset(flash[0], 0x3c, sizeof(flash[0]));
  memset(flash[9], 0xc3, sizeof(flash[9]));
  for (uint32_t i = 0U; i < PAYLOAD_SIZE; i++) {
    old_value[i] = (uint8_t)(i * 3U);
    new_value[i] = (uint8_t)(i * 5U + 7U);
    last_value[i] = (uint8_t)(i * 11U + 9U);
  }
  attach();
  assert(nand_journal_open(&journal) == NAND_JOURNAL_ERR_CORRUPT);
  assert(nand_journal_format(&journal, old_value) == NAND_COW_OK);
  attach();
  assert(nand_journal_open(&journal) == NAND_COW_OK);
  assert(memcmp(payload, old_value, PAYLOAD_SIZE) == 0);
  memcpy(snapshot, flash, sizeof(snapshot));
  memcpy(snapshot_next, next_page, sizeof(next_page));

  assert(nand_journal_commit(&journal, new_value) == NAND_COW_OK);
  attach();
  assert(nand_journal_open(&journal) == NAND_COW_OK);
  assert(memcmp(payload, new_value, PAYLOAD_SIZE) == 0);

  /* A single damaged newest copy can be recovered from its peer. */
  flash[journal.active[0]][0][0] = 0U;
  attach();
  assert(nand_journal_open(&journal) == NAND_COW_OK);
  assert(memcmp(payload, new_value, PAYLOAD_SIZE) == 0);
  assert(nand_journal_commit(&journal, last_value) == NAND_COW_OK);
  assert(journal.active[0] == 5U && journal.active[1] == 6U);
  attach();
  assert(nand_journal_open(&journal) == NAND_COW_OK);
  assert(memcmp(payload, last_value, PAYLOAD_SIZE) == 0);

  restore();
  assert(nand_journal_commit(&journal, new_value) == NAND_COW_OK);
  flash[journal.active[0]][0][0] = 0U;
  flash[journal.active[1]][0][0] = 0U;
  attach();
  assert(nand_journal_open(&journal) == NAND_JOURNAL_ERR_CORRUPT);

  /* No older snapshot may be used if both current replicas disappear. */
  restore();
  assert(nand_journal_commit(&journal, new_value) == NAND_COW_OK);
  memset(flash[journal.active[0]], 0xff, sizeof(flash[0]));
  memset(flash[journal.active[1]], 0xff, sizeof(flash[0]));
  attach();
  assert(nand_journal_open(&journal) == NAND_JOURNAL_ERR_CORRUPT);

  restore();
  corrupt_written_pair = true;
  assert(nand_journal_commit(&journal, new_value) == NAND_COW_ERR_VERIFY);
  corrupt_written_pair = false;
  attach();
  assert(nand_journal_open(&journal) == NAND_COW_OK);
  assert(memcmp(payload, old_value, PAYLOAD_SIZE) == 0);

  restore();
  fail_read_block = 3;
  read_error = NAND_COW_ERR_IO;
  assert(nand_journal_open(&journal) == NAND_COW_ERR_IO);
  fail_read_block = 3;
  read_error = NAND_JOURNAL_DEVICE_CORRUPT;
  assert(nand_journal_open(&journal) == NAND_COW_OK);
  assert(memcmp(payload, old_value, PAYLOAD_SIZE) == 0);

  for (volatile unsigned n = 1U; n <= 2U * (RECORD_PAGES + 1U) + 2U; n++) {
    restore();
    fail_at = n;
    assert(nand_journal_commit(&journal, new_value) == NAND_COW_ERR_DEST_BAD);
    assert(nand_journal_commit(&journal, last_value) == NAND_JOURNAL_ERR_STATE);
    fail_at = 0U;
    attach();
    assert(nand_journal_open(&journal) == NAND_COW_OK);
    assert(memcmp(payload, old_value, PAYLOAD_SIZE) == 0 ||
           memcmp(payload, new_value, PAYLOAD_SIZE) == 0);

    for (volatile unsigned phase = 0U; phase < 2U; phase++) {
      restore();
      cut_at = n;
      cut_after = phase != 0U;
      if (setjmp(cut) == 0) {
        (void)nand_journal_commit(&journal, new_value);
        assert(false);
      }
      cut_at = 0U;
      attach();
      assert(nand_journal_open(&journal) == NAND_COW_OK);
      assert(memcmp(payload, old_value, PAYLOAD_SIZE) == 0 ||
             memcmp(payload, new_value, PAYLOAD_SIZE) == 0);
      assert(nand_journal_commit(&journal, last_value) == NAND_COW_OK);
      attach();
      assert(nand_journal_open(&journal) == NAND_COW_OK);
      assert(memcmp(payload, last_value, PAYLOAD_SIZE) == 0);
      for (uint32_t p = 0U; p < PAGES; p++) {
        for (uint32_t i = 0U; i < PAGE_SIZE; i++) {
          assert(flash[0][p][i] == 0x3cU);
          assert(flash[9][p][i] == 0xc3U);
        }
      }
    }
  }

  /* Interrupt the next update at every step, including replica repair. */
  restore();
  cut_at = RECORD_PAGES + 1U;
  cut_after = true;
  if (setjmp(cut) == 0) {
    (void)nand_journal_commit(&journal, new_value);
    assert(false);
  }
  cut_at = 0U;
  attach();
  assert(nand_journal_open(&journal) == NAND_COW_OK);
  assert(memcmp(payload, new_value, PAYLOAD_SIZE) == 0);
  assert(journal.copies != 3U);
  memcpy(repair_snapshot, flash, sizeof(flash));
  memcpy(repair_next, next_page, sizeof(next_page));

  for (volatile unsigned n = 1U; n <= 3U * (RECORD_PAGES + 1U) + 4U; n++) {
    for (volatile unsigned phase = 0U; phase < 2U; phase++) {
      memcpy(flash, repair_snapshot, sizeof(flash));
      memcpy(next_page, repair_next, sizeof(next_page));
      mutations = 0U;
      cut_at = n;
      cut_after = phase != 0U;
      attach();
      assert(nand_journal_open(&journal) == NAND_COW_OK);
      if (setjmp(cut) == 0) {
        (void)nand_journal_commit(&journal, last_value);
        assert(false);
      }
      cut_at = 0U;
      attach();
      assert(nand_journal_open(&journal) == NAND_COW_OK);
      assert(memcmp(payload, new_value, PAYLOAD_SIZE) == 0 ||
             memcmp(payload, last_value, PAYLOAD_SIZE) == 0);
    }
  }

  /* A blank-looking attempted page after reopen must still be erased. */
  restore();
  assert(nand_journal_commit(&journal, new_value) == NAND_COW_OK);
  assert(nand_journal_commit(&journal, last_value) == NAND_COW_OK);
  next_page[1] = 1U;
  assert(nand_journal_open(&journal) == NAND_COW_OK);
  assert(nand_journal_commit(&journal, old_value) == NAND_COW_OK);

  /* Reuse known-erased slots without a second erase in the same session. */
  restore();
  assert(nand_journal_commit(&journal, new_value) == NAND_COW_OK);
  assert(nand_journal_commit(&journal, last_value) == NAND_COW_OK);
  memcpy(repair_snapshot, flash, sizeof(flash));
  memcpy(repair_next, next_page, sizeof(next_page));
  running_snapshot = journal;
  erases = mutations = 0U;
  assert(nand_journal_commit(&journal, old_value) == NAND_COW_OK);
  assert(erases == 2U);
  running_mutations = mutations;

  for (volatile unsigned n = 1U; n <= running_mutations; n++) {
    memcpy(flash, repair_snapshot, sizeof(flash));
    memcpy(next_page, repair_next, sizeof(next_page));
    journal = running_snapshot;
    memcpy(payload, last_value, PAYLOAD_SIZE);
    mutations = 0U;
    fail_at = n;
    assert(nand_journal_commit(&journal, old_value) == NAND_COW_ERR_DEST_BAD);
    assert(nand_journal_commit(&journal, new_value) == NAND_JOURNAL_ERR_STATE);
    fail_at = 0U;
    attach();
    assert(nand_journal_open(&journal) == NAND_COW_OK);
    assert(memcmp(payload, last_value, PAYLOAD_SIZE) == 0 ||
           memcmp(payload, old_value, PAYLOAD_SIZE) == 0);

    for (volatile unsigned phase = 0U; phase < 2U; phase++) {
      memcpy(flash, repair_snapshot, sizeof(flash));
      memcpy(next_page, repair_next, sizeof(next_page));
      journal = running_snapshot;
      memcpy(payload, last_value, PAYLOAD_SIZE);
      mutations = 0U;
      cut_at = n;
      cut_after = phase != 0U;
      if (setjmp(cut) == 0) {
        (void)nand_journal_commit(&journal, old_value);
        assert(false);
      }
      cut_at = 0U;
      attach();
      assert(nand_journal_open(&journal) == NAND_COW_OK);
      assert(memcmp(payload, last_value, PAYLOAD_SIZE) == 0 ||
             memcmp(payload, old_value, PAYLOAD_SIZE) == 0);
      assert(nand_journal_commit(&journal, new_value) == NAND_COW_OK);
      attach();
      assert(nand_journal_open(&journal) == NAND_COW_OK);
      assert(memcmp(payload, new_value, PAYLOAD_SIZE) == 0);
    }
  }
  return 0;
}
