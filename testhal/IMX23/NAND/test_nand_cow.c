#include <assert.h>
#include <setjmp.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "nand_cow.h"

#define BLOCKS 3U
#ifndef PAGES
#define PAGES 8U
#endif
#ifndef PAGE_SIZE
#define PAGE_SIZE 16U
#endif
#ifndef COPY_PAGES
#define COPY_PAGES 6U
#endif

static uint8_t flash[BLOCKS][PAGES][PAGE_SIZE];
static uint8_t source_snapshot[PAGES][PAGE_SIZE];
static uint8_t expected[PAGE_SIZE], actual[PAGE_SIZE], update[PAGE_SIZE];
static uint32_t next_page[BLOCKS];
static unsigned mutations, cut_at, fail_at, fail_read_at, reads;
static int read_failure;
static bool corrupt_after_write;
static jmp_buf cut;

static int read_page(void *ctx, uint32_t block, uint32_t page, uint8_t *data) {
  (void)ctx;
  assert(block < BLOCKS && page < PAGES);
  if (++reads == fail_read_at) {
    return read_failure;
  }
  memcpy(data, flash[block][page], PAGE_SIZE);
  return 0;
}

static int write_page(void *ctx, uint32_t block, uint32_t page,
                      const uint8_t *data) {
  (void)ctx;
  assert(block == 1U && page == next_page[block]++);
  if (++mutations == cut_at) {
    flash[block][page][0] = 0U;
    if (page > 0U) {
      flash[block][page - 1U][0] = 0U;
    }
    longjmp(cut, 1);
  }
  if (mutations == fail_at) {
    flash[block][page][0] = 0U;
    return NAND_COW_DEVICE_BAD;
  }
  for (uint32_t i = 0U; i < PAGE_SIZE; i++) {
    assert((flash[block][page][i] & data[i]) == data[i]);
    flash[block][page][i] &= data[i];
  }
  if (corrupt_after_write && page == COPY_PAGES - 1U) {
    flash[block][0][0] &= (uint8_t)~0x10U;
  }
  return 0;
}

static int erase_block(void *ctx, uint32_t block) {
  (void)ctx;
  assert(block == 1U);
  if (++mutations == cut_at) {
    memset(flash[block][0], 0xff, PAGE_SIZE);
    longjmp(cut, 1);
  }
  if (mutations == fail_at) {
    return NAND_COW_DEVICE_BAD;
  }
  memset(flash[block], 0xff, sizeof(flash[block]));
  next_page[block] = 0U;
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

static void reset_flash(void) {
  memset(flash, 0xff, sizeof(flash));
  for (uint32_t p = 0U; p < PAGES; p++) {
    for (uint32_t i = 0U; i < PAGE_SIZE; i++) {
      flash[0][p][i] = (uint8_t)(0xf0U | ((p + i) & 0x0fU));
    }
  }
  memcpy(source_snapshot, flash[0], sizeof(source_snapshot));
  for (uint32_t i = 0U; i < PAGE_SIZE; i++) {
    update[i] = flash[0][2][i] & 0xc3U;
  }
  memset(next_page, 0, sizeof(next_page));
  mutations = 0U;
  reads = 0U;
  cut_at = 0U;
  fail_at = 0U;
  fail_read_at = 0U;
  read_failure = NAND_COW_ERR_IO;
  corrupt_after_write = false;
}

static int copy(void) {
  return nand_cow_copy(&device, 0U, COPY_PAGES, 1U, COPY_PAGES, 2U, update,
                       expected, actual);
}

int main(void) {
  reset_flash();
  assert(copy() == NAND_COW_OK);
  assert(mutations == COPY_PAGES + 1U);
  assert(memcmp(flash[0], source_snapshot, sizeof(source_snapshot)) == 0);
  for (uint32_t p = 0U; p < COPY_PAGES; p++) {
    const uint8_t *want = p == 2U ? update : source_snapshot[p];
    assert(memcmp(flash[1][p], want, PAGE_SIZE) == 0);
  }
  for (uint32_t p = COPY_PAGES; p < PAGES; p++) {
    for (uint32_t i = 0U; i < PAGE_SIZE; i++) {
      assert(flash[1][p][i] == 0xffU);
    }
  }

  reset_flash();
  assert(nand_cow_copy(&device, NAND_COW_ERASED_BLOCK, 0U, 1U, COPY_PAGES,
                       NAND_COW_NO_UPDATE, NULL, expected, actual) ==
         NAND_COW_OK);
  for (uint32_t p = 0U; p < COPY_PAGES; p++) {
    for (uint32_t i = 0U; i < PAGE_SIZE; i++) {
      assert(flash[1][p][i] == 0xffU);
    }
  }

  reset_flash();
  assert(nand_cow_copy(&device, 0U, COPY_PAGES, 0U, COPY_PAGES, 2U, update,
                       expected, actual) == NAND_COW_ERR_INVAL);
  assert(nand_cow_copy(&device, 0U, COPY_PAGES, 1U, PAGES + 1U, 2U, update,
                       expected, actual) == NAND_COW_ERR_INVAL);
  assert(nand_cow_copy(&device, 0U, COPY_PAGES, 1U, COPY_PAGES, 2U, update,
                       expected, expected) == NAND_COW_ERR_INVAL);
  memset(update, 0xff, sizeof(update));
  assert(copy() == NAND_COW_ERR_PROGRAM);
  assert(mutations == 0U);

  reset_flash();
  corrupt_after_write = true;
  assert(copy() == NAND_COW_ERR_VERIFY);
  assert(memcmp(flash[0], source_snapshot, sizeof(source_snapshot)) == 0);

  reset_flash();
  fail_read_at = 3U;
  assert(copy() == NAND_COW_ERR_IO);
  assert(memcmp(flash[0], source_snapshot, sizeof(source_snapshot)) == 0);

  reset_flash();
  fail_read_at = COPY_PAGES + 3U;
  assert(copy() == NAND_COW_ERR_IO);
  assert(memcmp(flash[0], source_snapshot, sizeof(source_snapshot)) == 0);

  reset_flash();
  fail_read_at = 1U;
  read_failure = NAND_COW_DEVICE_BAD;
  assert(copy() == NAND_COW_ERR_SOURCE_BAD);
  assert(mutations == 0U);

  reset_flash();
  fail_read_at = COPY_PAGES + 3U;
  read_failure = NAND_COW_DEVICE_BAD;
  assert(copy() == NAND_COW_ERR_DEST_BAD);

  for (unsigned n = 1U; n <= COPY_PAGES + 1U; n++) {
    reset_flash();
    fail_at = n;
    assert(copy() == NAND_COW_ERR_DEST_BAD);
    assert(memcmp(flash[0], source_snapshot, sizeof(source_snapshot)) == 0);

    reset_flash();
    cut_at = n;
    if (setjmp(cut) == 0) {
      (void)copy();
      assert(false);
    }
    assert(memcmp(flash[0], source_snapshot, sizeof(source_snapshot)) == 0);
    cut_at = 0U;
    assert(copy() == NAND_COW_OK);
    assert(memcmp(flash[0], source_snapshot, sizeof(source_snapshot)) == 0);
    for (uint32_t p = 0U; p < COPY_PAGES; p++) {
      const uint8_t *want = p == 2U ? update : source_snapshot[p];
      assert(memcmp(flash[1][p], want, PAGE_SIZE) == 0);
    }
  }
  return 0;
}
