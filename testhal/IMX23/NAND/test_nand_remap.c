#include <assert.h>
#include <setjmp.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "hal.h"
#include "nand_lfs.h"
#include "nand_remap.h"

#define BLOCKS 24U
#ifndef PAGES
#define PAGES 8U
#endif
#ifndef PAGE_SIZE
#define PAGE_SIZE 64U
#endif
#ifndef COPY_PAGES
#define COPY_PAGES 6U
#endif
#define LOGICAL 8U

static uint8_t flash[BLOCKS][PAGES][PAGE_SIZE];
static uint8_t snapshot[BLOCKS][PAGES][PAGE_SIZE];
static uint32_t next_page[BLOCKS], snapshot_next[BLOCKS];
static bool bad[BLOCKS];
static uint8_t current[256], next[256], used[8], record[3U * PAGE_SIZE];
static uint8_t journal_page[PAGE_SIZE], expected[PAGE_SIZE], actual[PAGE_SIZE];
static uint8_t data0[PAGE_SIZE], data1[PAGE_SIZE], update[PAGE_SIZE], rewrite[PAGE_SIZE];
static uint8_t result[PAGE_SIZE];
static nand_remap_t remap;
static nand_lfs_t volume;
static unsigned mutations, cut_at, total_mutations;
static unsigned data_writes;
static bool cut_after, fail_next_data;
static int failed_block = -1;
static bool protect_failed;
static jmp_buf cut;
static const uint32_t slots[] = {2U, 3U, 4U, 5U, 6U, 7U};
static void restore(void);

void *chHeapAlloc(void *heap, size_t size) {
  (void)heap;
  return malloc(size);
}

void chHeapFree(void *p) {
  free(p);
}

static int read_page(void *ctx, uint32_t block, uint32_t page, uint8_t *data) {
  (void)ctx;
  assert(block < BLOCKS && page < PAGES);
  memcpy(data, flash[block][page], PAGE_SIZE);
  return 0;
}

static int write_page(void *ctx, uint32_t block, uint32_t page,
                      const uint8_t *data) {
  bool interrupted;
  (void)ctx;
  assert(block >= 2U && block < BLOCKS && page == next_page[block]++);
  assert(!protect_failed || (int)block != failed_block);
  if (block >= 8U) {
    data_writes++;
  }
  interrupted = ++mutations == cut_at;
  if (interrupted && !cut_after) {
    memcpy(flash[block][page], data, PAGE_SIZE / 2U);
    if (page != 0U) {
      flash[block][page - 1U][0] = 0U;
    }
    longjmp(cut, 1);
  }
  for (uint32_t i = 0U; i < PAGE_SIZE; i++) {
    assert((flash[block][page][i] & data[i]) == data[i]);
    flash[block][page][i] &= data[i];
  }
  if (interrupted) {
    longjmp(cut, 1);
  }
  return 0;
}

static int erase_block(void *ctx, uint32_t block) {
  bool interrupted;
  (void)ctx;
  assert(block >= 2U && block < BLOCKS);
  assert(!protect_failed || (int)block != failed_block);
  if (fail_next_data && block >= 8U) {
    fail_next_data = false;
    failed_block = (int)block;
    return NAND_COW_DEVICE_BAD;
  }
  interrupted = ++mutations == cut_at;
  if (interrupted && !cut_after) {
    memset(flash[block][0], 0xff, PAGE_SIZE / 2U);
    longjmp(cut, 1);
  }
  memset(flash[block], 0xff, sizeof(flash[block]));
  next_page[block] = 0U;
  if (interrupted) {
    longjmp(cut, 1);
  }
  return 0;
}

static int is_bad(void *ctx, uint32_t block) {
  (void)ctx;
  assert(block < BLOCKS);
  return bad[block] ? 1 : 0;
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
  const nand_remap_config_t cfg = {
    .dev = &device,
    .first_block = 2U,
    .end_block = BLOCKS,
    .logical_blocks = LOGICAL,
    .copy_pages = COPY_PAGES,
    .journal_slots = slots,
    .journal_slot_count = 6U,
    .volume_id = 0x12345678U,
    .is_bad = is_bad,
    .current = current,
    .next = next,
    .payload_capacity = sizeof(current),
    .used = used,
    .used_capacity = sizeof(used),
    .journal_record = record,
    .journal_record_capacity = sizeof(record),
    .journal_page = journal_page,
    .copy_expected = expected,
    .copy_actual = actual,
  };
  assert(nand_remap_init(&remap, &cfg) == NAND_COW_OK);
}

static void check_base(void) {
  assert(nand_remap_read(&remap, 0U, 0U, result, PAGE_SIZE) == NAND_COW_OK);
  assert(memcmp(result, data0, PAGE_SIZE) == 0);
  assert(nand_remap_read(&remap, 1U, 0U, result, PAGE_SIZE) == NAND_COW_OK);
  assert(memcmp(result, data1, PAGE_SIZE) == 0);
}

static uint32_t lfs_blocks(void *ctx) {
  (void)ctx;
  return LOGICAL;
}

static int lfs_read_block(void *ctx, uint32_t block, uint32_t off,
                          uint8_t *data, uint32_t size) {
  return nand_remap_read(ctx, block, off, data, size);
}

static int lfs_write_page(void *ctx, uint32_t block, uint32_t page,
                          const uint8_t *data, uint32_t size) {
  if (size != PAGE_SIZE) {
    return NAND_COW_ERR_INVAL;
  }
  return nand_remap_program(ctx, block, page, data);
}

static int lfs_erase_block(void *ctx, uint32_t block) {
  return nand_remap_erase(ctx, block);
}

static void check_littlefs(void) {
  static uint8_t content[PAGE_SIZE * 2U + 9U], readback[sizeof(content)];
  static uint8_t file_buffer[PAGE_SIZE];
  static const struct lfs_file_config file_config = {.buffer = file_buffer};
  static unsigned points[8], lfs_mutations;
  static lfs_file_t file;
  const nand_lfs_bd_t bd = {
    .ctx = &remap,
    .page_size = PAGE_SIZE,
    .block_size = PAGE_SIZE * PAGES,
    .lblocks = lfs_blocks,
    .lread = lfs_read_block,
    .lwrite_page = lfs_write_page,
    .lerase = lfs_erase_block,
  };
  lfs_t *lfs = nand_lfs_handle(&volume);

  restore();
  assert(nand_remap_format(&remap) == NAND_COW_OK);
  assert(nand_lfs_mount_dist3(&volume, &bd, 0U, LOGICAL, true) == LFS_ERR_OK);
  for (uint32_t i = 0U; i < sizeof(content); i++) {
    content[i] = (uint8_t)(i * 13U);
  }
  assert(lfs_file_open(lfs, &file, "file", LFS_O_WRONLY | LFS_O_CREAT) == 0);
  assert(lfs_file_write(lfs, &file, content, sizeof(content)) ==
         (lfs_ssize_t)sizeof(content));
  assert(lfs_file_close(lfs, &file) == 0);
  assert(lfs_rename(lfs, "file", "renamed") == 0);
  assert(nand_lfs_unmount(&volume) == 0);
  attach();
  assert(nand_remap_open(&remap) == NAND_COW_OK);
  assert(nand_lfs_mount_dist3(&volume, &bd, 0U, LOGICAL, false) == LFS_ERR_OK);
  assert(lfs_file_open(lfs, &file, "renamed", LFS_O_RDONLY) == 0);
  assert(lfs_file_read(lfs, &file, readback, sizeof(readback)) ==
         (lfs_ssize_t)sizeof(readback));
  assert(memcmp(content, readback, sizeof(content)) == 0);
  assert(lfs_file_close(lfs, &file) == 0);
  assert(nand_lfs_unmount(&volume) == 0);

  memcpy(snapshot, flash, sizeof(flash));
  memcpy(snapshot_next, next_page, sizeof(next_page));
  attach();
  assert(nand_remap_open(&remap) == NAND_COW_OK);
  assert(nand_lfs_mount_dist3(&volume, &bd, 0U, LOGICAL, false) == LFS_ERR_OK);
  mutations = 0U;
  assert(lfs_file_opencfg(lfs, &file, "cut", LFS_O_WRONLY | LFS_O_CREAT,
                          &file_config) == 0);
  assert(lfs_file_write(lfs, &file, content, sizeof(content)) ==
         (lfs_ssize_t)sizeof(content));
  assert(lfs_file_close(lfs, &file) == 0);
  lfs_mutations = mutations;
  assert(lfs_mutations > 8U);
  assert(nand_lfs_unmount(&volume) == 0);
  points[0] = 1U;
  points[1] = 2U;
  points[2] = lfs_mutations / 8U;
  points[3] = lfs_mutations / 4U;
  points[4] = lfs_mutations / 3U;
  points[5] = lfs_mutations / 2U;
  points[6] = lfs_mutations - 1U;
  points[7] = lfs_mutations;
  for (volatile unsigned i = 0U; i < 8U; i++) {
    for (volatile unsigned phase = 0U; phase < 2U; phase++) {
      memcpy(flash, snapshot, sizeof(flash));
      memcpy(next_page, snapshot_next, sizeof(next_page));
      mutations = 0U;
      cut_at = 0U;
      cut_after = phase != 0U;
      attach();
      assert(nand_remap_open(&remap) == NAND_COW_OK);
      assert(nand_lfs_mount_dist3(&volume, &bd, 0U, LOGICAL, false) == 0);
      mutations = 0U;
      cut_at = points[i];
      if (setjmp(cut) == 0) {
        assert(lfs_file_opencfg(lfs, &file, "cut",
                                LFS_O_WRONLY | LFS_O_CREAT, &file_config) == 0);
        assert(lfs_file_write(lfs, &file, content, sizeof(content)) ==
               (lfs_ssize_t)sizeof(content));
        assert(lfs_file_close(lfs, &file) == 0);
        assert(false);
      }
      cut_at = 0U;
      attach();
      assert(nand_remap_open(&remap) == NAND_COW_OK);
      assert(nand_lfs_mount_dist3(&volume, &bd, 0U, LOGICAL, false) == 0);
      assert(lfs_file_opencfg(lfs, &file, "renamed", LFS_O_RDONLY,
                              &file_config) == 0);
      assert(lfs_file_read(lfs, &file, readback, sizeof(readback)) ==
             (lfs_ssize_t)sizeof(readback));
      assert(memcmp(content, readback, sizeof(content)) == 0);
      assert(lfs_file_close(lfs, &file) == 0);
      assert(lfs_file_opencfg(lfs, &file, "recovery",
                              LFS_O_WRONLY | LFS_O_CREAT, &file_config) == 0);
      assert(lfs_file_write(lfs, &file, content, PAGE_SIZE) ==
             (lfs_ssize_t)PAGE_SIZE);
      assert(lfs_file_close(lfs, &file) == 0);
      assert(nand_lfs_unmount(&volume) == 0);
    }
  }
}

static void restore(void) {
  memcpy(flash, snapshot, sizeof(flash));
  memcpy(next_page, snapshot_next, sizeof(next_page));
  memset(bad, 0, sizeof(bad));
  mutations = cut_at = 0U;
  cut_after = fail_next_data = protect_failed = false;
  failed_block = -1;
  attach();
  assert(nand_remap_open(&remap) == NAND_COW_OK);
  check_base();
}

int main(void) {
  bool source_found = false;
  memset(flash, 0xff, sizeof(flash));
  memset(flash[0], 0x33, sizeof(flash[0]));
  memset(flash[1], 0x55, sizeof(flash[1]));
  memset(data0, 0xa5, sizeof(data0));
  memset(data1, 0xb6, sizeof(data1));
  memset(update, 0x3c, sizeof(update));
  attach();
  assert(nand_remap_open(&remap) == NAND_JOURNAL_ERR_CORRUPT);
  assert(nand_remap_format(&remap) == NAND_COW_OK);
  data_writes = 0U;
  assert(nand_remap_program(&remap, 0U, 0U, data0) == NAND_COW_OK);
  assert(data_writes == 1U);
  assert(nand_remap_program(&remap, 1U, 0U, data1) == NAND_COW_OK);
  check_base();
  memcpy(snapshot, flash, sizeof(flash));
  memcpy(snapshot_next, next_page, sizeof(next_page));

  /* The unprogrammed tail is logically erased even if physically disturbed. */
  for (uint32_t b = 8U; b < BLOCKS; b++) {
    if (memcmp(flash[b][0], data0, PAGE_SIZE) == 0) {
      memset(flash[b][2], 0, PAGE_SIZE);
      source_found = true;
      break;
    }
  }
  assert(source_found);
  assert(nand_remap_read(&remap, 0U, 2U * PAGE_SIZE, result, PAGE_SIZE) ==
         NAND_COW_OK);
  for (uint32_t i = 0U; i < PAGE_SIZE; i++) {
    assert(result[i] == 0xffU);
  }
  data_writes = 0U;
  assert(nand_remap_program(&remap, 0U, 2U, update) == NAND_COW_OK);
  assert(data_writes == 3U);
  attach();
  assert(nand_remap_open(&remap) == NAND_COW_OK);
  for (uint32_t i = 0U; i < PAGE_SIZE; i++) {
    rewrite[i] = data0[i] & update[i];
  }
  data_writes = 0U;
  assert(nand_remap_program(&remap, 0U, 0U, rewrite) == NAND_COW_OK);
  assert(data_writes == 3U);
  assert(nand_remap_read(&remap, 0U, 2U * PAGE_SIZE, result, PAGE_SIZE) ==
         NAND_COW_OK);
  assert(memcmp(result, update, PAGE_SIZE) == 0);
  assert(nand_remap_erase(&remap, 0U) == NAND_COW_OK);
  data_writes = 0U;
  assert(nand_remap_program(&remap, 0U, 0U, data0) == NAND_COW_OK);
  assert(data_writes == 1U);
  attach();
  assert(nand_remap_open(&remap) == NAND_COW_OK);
  assert(nand_remap_read(&remap, 0U, 2U * PAGE_SIZE, result, PAGE_SIZE) ==
         NAND_COW_OK);
  for (uint32_t i = 0U; i < PAGE_SIZE; i++) {
    assert(result[i] == 0xffU);
  }

  restore();
  mutations = 0U;
  assert(nand_remap_program(&remap, 0U, 2U, update) == NAND_COW_OK);
  total_mutations = mutations;
  assert(total_mutations > 3U);
  attach();
  assert(nand_remap_open(&remap) == NAND_COW_OK);
  check_base();
  assert(nand_remap_read(&remap, 0U, 2U * PAGE_SIZE, result, PAGE_SIZE) ==
         NAND_COW_OK);
  assert(memcmp(result, update, PAGE_SIZE) == 0);

  restore();
  /* Rebuilding the bad-block scan must not renumber the existing mapping. */
  bad[8] = true;
  attach();
  assert(nand_remap_open(&remap) == NAND_COW_OK);
  check_base();

  restore();
  fail_next_data = true;
  assert(nand_remap_program(&remap, 0U, 2U, update) == NAND_COW_OK);
  assert(failed_block >= 8);
  protect_failed = true;
  attach();
  assert(nand_remap_open(&remap) == NAND_COW_OK);
  check_base();
  for (unsigned i = 0U; i < 12U; i++) {
    assert(nand_remap_erase(&remap, 2U) == NAND_COW_OK);
    assert(nand_remap_program(&remap, 2U, 0U, update) == NAND_COW_OK);
  }

  restore();
  memset(result, 0xff, sizeof(result));
  assert(nand_remap_program(&remap, 0U, 0U, result) == NAND_COW_ERR_PROGRAM);
  check_base();

  restore();
  for (uint32_t b = 8U; b < BLOCKS; b++) {
    bad[b] = true;
  }
  mutations = 0U;
  assert(nand_remap_program(&remap, 0U, 2U, update) == NAND_REMAP_ERR_SPACE);
  assert(mutations == 0U);
  check_base();

  restore();
  for (uint32_t b = 17U; b < BLOCKS; b++) {
    bad[b] = true;
  }
  mutations = 0U;
  assert(nand_remap_format(&remap) == NAND_REMAP_ERR_SPACE);
  assert(mutations == 0U);
  memset(bad, 0, sizeof(bad));
  attach();
  assert(nand_remap_open(&remap) == NAND_COW_OK);
  check_base();

  for (volatile unsigned n = 1U; n <= total_mutations; n++) {
    for (volatile unsigned phase = 0U; phase < 2U; phase++) {
      restore();
      cut_at = n;
      cut_after = phase != 0U;
      if (setjmp(cut) == 0) {
        (void)nand_remap_program(&remap, 0U, 2U, update);
        assert(false);
      }
      cut_at = 0U;
      attach();
      assert(nand_remap_open(&remap) == NAND_COW_OK);
      check_base();
      assert(nand_remap_read(&remap, 0U, 2U * PAGE_SIZE, result, PAGE_SIZE) ==
             NAND_COW_OK);
      if (memcmp(result, update, PAGE_SIZE) != 0) {
        for (uint32_t i = 0U; i < PAGE_SIZE; i++) {
          assert(result[i] == 0xffU);
        }
      }
      assert(nand_remap_erase(&remap, 2U) == NAND_COW_OK);
      assert(nand_remap_program(&remap, 2U, 0U, update) == NAND_COW_OK);
      check_base();
      for (uint32_t p = 0U; p < PAGES; p++) {
        for (uint32_t i = 0U; i < PAGE_SIZE; i++) {
          assert(flash[0][p][i] == 0x33U);
          assert(flash[1][p][i] == 0x55U);
        }
      }
    }
  }

  restore();
  assert(nand_remap_program(&remap, 0U, 2U, update) == NAND_COW_OK);
  memcpy(snapshot, flash, sizeof(flash));
  memcpy(snapshot_next, next_page, sizeof(next_page));
  mutations = 0U;
  assert(nand_remap_program(&remap, 0U, 0U, rewrite) == NAND_COW_OK);
  total_mutations = mutations;
  for (volatile unsigned n = 1U; n <= total_mutations; n++) {
    for (volatile unsigned phase = 0U; phase < 2U; phase++) {
      restore();
      cut_at = n;
      cut_after = phase != 0U;
      if (setjmp(cut) == 0) {
        (void)nand_remap_program(&remap, 0U, 0U, rewrite);
        assert(false);
      }
      cut_at = 0U;
      attach();
      assert(nand_remap_open(&remap) == NAND_COW_OK);
      assert(nand_remap_read(&remap, 0U, 0U, result, PAGE_SIZE) == NAND_COW_OK);
      assert(memcmp(result, data0, PAGE_SIZE) == 0 ||
             memcmp(result, rewrite, PAGE_SIZE) == 0);
      assert(nand_remap_read(&remap, 0U, 2U * PAGE_SIZE, result, PAGE_SIZE) ==
             NAND_COW_OK);
      assert(memcmp(result, update, PAGE_SIZE) == 0);
    }
  }
  restore();
  check_littlefs();
  return 0;
}
