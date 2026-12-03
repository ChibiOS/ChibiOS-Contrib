#include <stdlib.h>
#include "hal.h"
#include "../../../os/various/devices_lib/nand/nand_lfs.c"

static int mount_result;
static unsigned mounts;
static unsigned formats;
static uint32_t accessed_block;
static unsigned accesses;
static uint32_t read_offsets[4];
static uint32_t read_lengths[4];
static unsigned reads;
static unsigned fail_read;
static uint32_t written_page;

void *chHeapAlloc(void *heap, size_t size) {
  (void)heap;
  return malloc(size);
}

void chHeapFree(void *p) {
  free(p);
}

int lfs_mount(lfs_t *lfs, const struct lfs_config *config) {
  (void)lfs;
  (void)config;
  mounts++;
  return mount_result;
}

int lfs_format(lfs_t *lfs, const struct lfs_config *config) {
  (void)lfs;
  (void)config;
  formats++;
  mount_result = LFS_ERR_OK;
  return LFS_ERR_OK;
}

int lfs_unmount(lfs_t *lfs) {
  (void)lfs;
  return LFS_ERR_OK;
}

static uint32_t blocks(void *ctx) {
  (void)ctx;
  return 16U;
}

static int read_block(void *ctx, uint32_t block, uint32_t off,
                      uint8_t *buffer, uint32_t len) {
  (void)ctx;
  (void)buffer;
  assert(reads < 4U);
  read_offsets[reads] = off;
  read_lengths[reads++] = len;
  accessed_block = block;
  accesses++;
  if (reads == fail_read) {
    return -1;
  }
  return 0;
}

static int write_page(void *ctx, uint32_t block, uint32_t page,
                      const uint8_t *buffer, uint32_t len) {
  (void)ctx;
  (void)buffer;
  (void)len;
  written_page = page;
  accessed_block = block;
  accesses++;
  return 0;
}

static int erase_block(void *ctx, uint32_t block) {
  (void)ctx;
  accessed_block = block;
  accesses++;
  return 0;
}

int main(void) {
  static nand_lfs_t nl;
  uint8_t buffer[512];
  const nand_lfs_bd_t bd = {
    .page_size = 512U,
    .block_size = 4096U,
    .lblocks = blocks,
    .lread = read_block,
    .lwrite_page = write_page,
    .lerase = erase_block,
  };

  mount_result = LFS_ERR_IO;
  assert(nand_lfs_mount(&nl, &bd, 2U, 5U, true) == LFS_ERR_IO);
  assert(mounts == 1U && formats == 0U && !nl.mounted);
  assert(nl.cfg.block_count == 5U && nl.base_lblock == 2U);

  mount_result = LFS_ERR_CORRUPT;
  assert(nand_lfs_mount(&nl, &bd, 2U, 5U, false) == LFS_ERR_CORRUPT);
  assert(formats == 0U && !nl.mounted);

  assert(nand_lfs_mount(&nl, &bd, 2U, 5U, true) == LFS_ERR_OK);
  assert(formats == 1U && nl.mounted);
  assert(nl.cfg.read(&nl.cfg, 4U, 0U, buffer, sizeof(buffer)) == 0);
  assert(accessed_block == 6U);
  assert(nl.cfg.prog(&nl.cfg, 0U, 0U, buffer, sizeof(buffer)) == 0);
  assert(accessed_block == 2U);
  assert(nl.cfg.erase(&nl.cfg, 4U) == 0);
  assert(accessed_block == 6U && accesses == 3U);
  assert(nl.cfg.read(&nl.cfg, 5U, 0U, buffer, sizeof(buffer)) == LFS_ERR_INVAL);
  assert(nl.cfg.prog(&nl.cfg, 5U, 0U, buffer, sizeof(buffer)) == LFS_ERR_INVAL);
  assert(nl.cfg.erase(&nl.cfg, 5U) == LFS_ERR_INVAL);
  assert(nl.cfg.prog(&nl.cfg, 0U, 0U, buffer, 1U) == LFS_ERR_INVAL);
  assert(accesses == 3U);
  assert(nand_lfs_mount(&nl, &bd, 15U, 2U, true) == LFS_ERR_INVAL);
  assert(nand_lfs_mount(&nl, &bd, 2U, 0U, true) == LFS_ERR_INVAL);
  assert(nand_lfs_mount(&nl, &bd, 17U, UINT32_MAX, true) == LFS_ERR_INVAL);
  assert(formats == 1U);

  {
    nand_lfs_bd_t mlc_bd = bd;
    mlc_bd.block_size = 512U * 128U;
    assert(nand_lfs_mount_dist3(&nl, &mlc_bd, 2U, 5U, false) == 0);
    assert(nl.cfg.block_size == 512U * 64U);
    assert(nl.cfg.prog(&nl.cfg, 0U, 0U, buffer, sizeof(buffer)) == 0);
    assert(written_page == 0U);
    assert(nl.cfg.prog(&nl.cfg, 0U, 512U, buffer, sizeof(buffer)) == 0);
    assert(written_page == 1U);
    assert(nl.cfg.prog(&nl.cfg, 0U, 2U * 512U, buffer, sizeof(buffer)) == 0);
    assert(written_page == 3U);
    assert(nl.cfg.prog(&nl.cfg, 0U, 63U * 512U, buffer, sizeof(buffer)) == 0);
    assert(written_page == 125U);
    assert(nl.cfg.prog(&nl.cfg, 0U, 64U * 512U, buffer, sizeof(buffer)) ==
           LFS_ERR_INVAL);
    reads = 0U;
    assert(nl.cfg.read(&nl.cfg, 4U, 2U * 512U - 10U, buffer, 20U) == 0);
    assert(accessed_block == 6U && reads == 2U);
    assert(read_offsets[0] == 2U * 512U - 10U && read_lengths[0] == 10U);
    assert(read_offsets[1] == 3U * 512U && read_lengths[1] == 10U);
    reads = 0U;
    fail_read = 2U;
    assert(nl.cfg.read(&nl.cfg, 0U, 2U * 512U - 10U, buffer, 20U) ==
           LFS_ERR_IO);
    fail_read = 0U;
    assert(nand_lfs_unmount(&nl) == 0);
    mlc_bd.block_size = 512U * 7U;
    assert(nand_lfs_mount_dist3(&nl, &mlc_bd, 2U, 5U, false) ==
           LFS_ERR_INVAL);
  }
  return 0;
}
