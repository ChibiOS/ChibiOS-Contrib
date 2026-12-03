#include <stdlib.h>
#include <string.h>
#include "hal.h"
#include "nand_lfs.h"

#define BLOCKS 16U
#define BLOCK_SIZE 4096U
#define PAGE_SIZE 512U
#define BASE 2U
#define COUNT 8U

static uint8_t flash[BLOCKS][BLOCK_SIZE];
static nand_lfs_t volume;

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
  lfs_file_t file;
  lfs_t *lfs = nand_lfs_handle(&volume);

  memset(flash, 0xff, sizeof(flash));
  assert(nand_lfs_mount(&volume, &bd, BASE, COUNT, true) == 0);
  assert(lfs_file_open(lfs, &file, "test", LFS_O_WRONLY | LFS_O_CREAT) == 0);
  assert(lfs_file_write(lfs, &file, content, sizeof(content)) == sizeof(content));
  assert(lfs_file_close(lfs, &file) == 0);
  assert(nand_lfs_unmount(&volume) == 0);
  assert(nand_lfs_mount(&volume, &bd, BASE, COUNT, false) == 0);
  assert(lfs_file_open(lfs, &file, "test", LFS_O_RDONLY) == 0);
  assert(lfs_file_read(lfs, &file, result, sizeof(result)) == sizeof(result));
  assert(memcmp(content, result, sizeof(content)) == 0);
  assert(lfs_file_close(lfs, &file) == 0);
  assert(nand_lfs_unmount(&volume) == 0);
  return 0;
}
