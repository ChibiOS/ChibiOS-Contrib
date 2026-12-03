#include <stdlib.h>
#include "hal.h"
#include "../../../os/various/devices_lib/nand/nand_lfs.c"

static int mount_result;
static unsigned mounts;
static unsigned formats;
static uint32_t accessed_block;
static unsigned accesses;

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
  (void)off;
  (void)buffer;
  (void)len;
  accessed_block = block;
  accesses++;
  return 0;
}

static int write_page(void *ctx, uint32_t block, uint32_t page,
                      const uint8_t *buffer, uint32_t len) {
  (void)ctx;
  (void)page;
  (void)buffer;
  (void)len;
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
  return 0;
}
