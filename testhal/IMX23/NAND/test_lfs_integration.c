#include <setjmp.h>
#include <stdlib.h>
#include <string.h>
#include "hal.h"
#include "nand_lfs.h"

#define BLOCKS 24U
#ifndef BLOCK_SIZE
#define BLOCK_SIZE 4096U
#endif
#ifndef PAGE_SIZE
#define PAGE_SIZE 512U
#endif
#define BASE 2U
#define COUNT 20U

static uint8_t flash[BLOCKS][BLOCK_SIZE];
static uint32_t last_programmed[BLOCKS];
static nand_lfs_t volume;
static jmp_buf power_cut;
static unsigned cut_after;
static unsigned order_violations;
static uint32_t rejected_page;
static uint32_t previous_page;
static uint8_t file_buffer[PAGE_SIZE];
static const struct lfs_file_config file_config = {
  .buffer = file_buffer,
};

static int mount_volume(const nand_lfs_bd_t *bd, bool format) {
#if defined(NAND_TEST_DIST3)
  return nand_lfs_mount_dist3(&volume, bd, BASE, COUNT, format);
#else
  return nand_lfs_mount(&volume, bd, BASE, COUNT, format);
#endif
}

void *chHeapAlloc(void *heap, size_t size) {
  (void)heap;
  return malloc(size);
}

void chHeapFree(void *p) {
  free(p);
}

static uint32_t blocks(void *ctx) {
  (void)ctx;
  return BLOCKS;
}

static int read_block(void *ctx, uint32_t block, uint32_t off,
                      uint8_t *buffer, uint32_t len) {
  (void)ctx;
  assert(block >= BASE && block < BASE + COUNT);
  assert(off <= BLOCK_SIZE && len <= BLOCK_SIZE - off);
  memcpy(buffer, &flash[block][off], len);
  return 0;
}

static int write_page(void *ctx, uint32_t block, uint32_t page,
                      const uint8_t *buffer, uint32_t len) {
  uint32_t off = page * PAGE_SIZE;
  (void)ctx;
  assert(block >= BASE && block < BASE + COUNT);
  assert(len == PAGE_SIZE && off <= BLOCK_SIZE - len);
  uint32_t expected = last_programmed[block] == UINT32_MAX
                      ? 0U : last_programmed[block] + 1U;
#if defined(NAND_TEST_DIST3)
  if (last_programmed[block] != UINT32_MAX && last_programmed[block] != 0U) {
    expected++;
  }
#endif
  if (page != expected) {
    order_violations++;
    rejected_page = page;
    previous_page = last_programmed[block];
    return -1;
  }
  last_programmed[block] = page;
  if (cut_after != 0U && --cut_after == 0U) {
    /* A program may be interrupted before its first observable bit change. */
    longjmp(power_cut, 1);
  }
  for (uint32_t i = 0; i < len; i++) {
    assert((flash[block][off + i] & buffer[i]) == buffer[i]);
    flash[block][off + i] &= buffer[i];
  }
  return 0;
}

static int erase_block(void *ctx, uint32_t block) {
  (void)ctx;
  assert(block >= BASE && block < BASE + COUNT);
  memset(flash[block], 0xff, BLOCK_SIZE);
  last_programmed[block] = UINT32_MAX;
  return 0;
}

int main(void) {
  const nand_lfs_bd_t bd = {
    .page_size = PAGE_SIZE,
    .block_size = BLOCK_SIZE,
    .lblocks = blocks,
    .lread = read_block,
    .lwrite_page = write_page,
    .lerase = erase_block,
  };
  const char content[] = "persistent data";
  char result[sizeof(content)];
  uint8_t payload[PAGE_SIZE * 3U + 37U];
  static lfs_file_t file;
  lfs_t *lfs = nand_lfs_handle(&volume);

  memset(flash, 0xff, sizeof(flash));
  for (uint32_t i = 0; i < BLOCKS; i++) {
    last_programmed[i] = UINT32_MAX;
  }
  assert(mount_volume(&bd, true) == 0);
  assert(lfs_file_open(lfs, &file, "test", LFS_O_WRONLY | LFS_O_CREAT) == 0);
  assert(lfs_file_write(lfs, &file, content, sizeof(content)) == sizeof(content));
  assert(lfs_file_close(lfs, &file) == 0);
  assert(nand_lfs_unmount(&volume) == 0);
  assert(mount_volume(&bd, false) == 0);
  assert(lfs_file_open(lfs, &file, "test", LFS_O_RDONLY) == 0);
  assert(lfs_file_read(lfs, &file, result, sizeof(result)) == sizeof(result));
  assert(memcmp(content, result, sizeof(content)) == 0);
  assert(lfs_file_close(lfs, &file) == 0);
  for (uint32_t i = 0; i < sizeof(payload); i++) {
    payload[i] = (uint8_t)(i * 13U);
  }
  for (unsigned i = 0; i < 40U; i++) {
    assert(lfs_file_open(lfs, &file, "bulk",
                         LFS_O_WRONLY | LFS_O_CREAT | LFS_O_TRUNC) == 0);
    assert(lfs_file_write(lfs, &file, payload, sizeof(payload)) ==
           (lfs_ssize_t)sizeof(payload));
    assert(lfs_file_sync(lfs, &file) == 0);
    assert(lfs_file_write(lfs, &file, payload, PAGE_SIZE + 3U) ==
           (lfs_ssize_t)(PAGE_SIZE + 3U));
    assert(lfs_file_close(lfs, &file) == 0);
    if (i % 5U == 0U) {
      assert(nand_lfs_unmount(&volume) == 0);
      assert(mount_volume(&bd, false) == 0);
    }
  }
  assert(lfs_rename(lfs, "bulk", "renamed") == 0);
  assert(lfs_remove(lfs, "renamed") == 0);
  assert(nand_lfs_unmount(&volume) == 0);
  assert(order_violations == 0U);

  assert(mount_volume(&bd, false) == 0);
  cut_after = 1U;
  if (setjmp(power_cut) == 0) {
    assert(lfs_file_opencfg(lfs, &file, "cut",
                            LFS_O_WRONLY | LFS_O_CREAT | LFS_O_TRUNC,
                            &file_config) == 0);
    assert(lfs_file_write(lfs, &file, payload, sizeof(payload)) ==
           (lfs_ssize_t)sizeof(payload));
    assert(lfs_file_close(lfs, &file) == 0);
    assert(false);
  }
  cut_after = 0U;
  assert(mount_volume(&bd, false) == 0);
  assert(lfs_file_opencfg(lfs, &file, "recovery",
                          LFS_O_WRONLY | LFS_O_CREAT | LFS_O_TRUNC,
                          &file_config) == LFS_ERR_IO);
  assert(order_violations == 1U && rejected_page == previous_page);
  assert(nand_lfs_unmount(&volume) == 0);
  return 0;
}
