#include <assert.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../../demos/IMX23/RT-IMX23-HELLO/nand_dhara.c"
#include "../../../demos/IMX23/RT-IMX23-HELLO/fatfs_ramdisk.c"
#include "dhara_littlefs.h"
#include "fatfs_shell.h"

struct BaseSequentialStream {
  int unused;
};

static IMX23NANDDriver nand;
static BaseSequentialStream stream;
RamDisk ramfs_disk;
static uint8_t ram_storage[512U * 32768U];
static FATFS ram_fs, nand_fs;
static uint8_t format_buffer[PAGE_SIZE];
static uint8_t flash[PHYSICAL_BLOCKS][PAGES_PER_BLOCK][PAGE_SIZE];
static unsigned next_page[PHYSICAL_BLOCKS], erases, programs;
static bool bad[PHYSICAL_BLOCKS], fail_program, fail_mark;
static int fail_read_page = -1;
static uint8_t content[PAGE_SIZE * 3U + 127U], result[sizeof(content)];
static char output[4096];
static size_t output_len;

void *chHeapAlloc(void *heap, size_t size) {
  (void)heap;
  return malloc(size);
}

void chHeapFree(void *p) {
  free(p);
}

int chprintf(BaseSequentialStream *chp, const char *fmt, ...) {
  va_list ap;
  int n;
  (void)chp;
  va_start(ap, fmt);
  n = vsnprintf(output + output_len, sizeof(output) - output_len, fmt, ap);
  va_end(ap);
  if (n > 0 && (size_t)n < sizeof(output) - output_len) output_len += (size_t)n;
  return n;
}

size_t streamWrite(BaseSequentialStream *chp, const uint8_t *data, size_t size) {
  (void)chp;
  assert(size <= sizeof(output) - output_len - 1U);
  memcpy(output + output_len, data, size);
  output_len += size;
  output[output_len] = '\0';
  return size;
}

bool ramfs_ensure(BaseSequentialStream *chp) {
  (void)chp;
  return true;
}

static void shell(const char *command, int argc, char **argv, bool mounted) {
  output_len = 0;
  output[0] = '\0';
  fatfs_shell_command(&stream, command, argc, argv, mounted);
}

static void test_shell(void) {
  FIL f;
  FILINFO info;
  UINT n;
  char data[4] = {0};
  char alias[300];
  char *mkdir_args[] = {"nand:/sub"};
  char *cp_args[] = {"ram:/ram.txt", "nand:/sub"};
  char *back_args[] = {"nand:/sub/ram.txt", "ram:/copy.txt"};
  char *root_copy[] = {"-f", "nand:/sub/ram.txt", "ram:"};
  char *ls_args[] = {"nand:/sub"};
  char *rm_args[] = {"nand:/sub"};
  char *rmdir_args[] = {"nand:/sub"};
  char *rm_file[] = {"nand:/sub/ram.txt"};
  char *root[] = {"ram:"};
  char *reserved[] = {"ram:/tftp.tmp"};
  char *badpath[] = {"ram:/dir/../x"};
  char *same_args[] = {"-f", "ram:/Long filename.txt", alias};
  char *unmounted[] = {"nand:/sub"};

  shell("ls", 1, unmounted, false);
  assert(strstr(output, "not mounted") != NULL);
  shell("mkdir", 1, mkdir_args, true);
  assert(output_len == 0U);
  shell("cp", 2, cp_args, true);
  assert(output_len == 0U);
  shell("ls", 1, ls_args, true);
  assert(strstr(output, "ram.txt") != NULL);
  shell("cat", 1, rm_file, true);
  assert(strcmp(output, "ram") == 0);
  shell("cp", 2, back_args, true);
  assert(output_len == 0U);
  shell("cp", 3, root_copy, true);
  assert(output_len == 0U);
  shell("ls", 1, rm_file, true);
  assert(strstr(output, "ram.txt") != NULL);
  assert(f_open(&f, "0:/copy.txt", FA_READ) == FR_OK);
  assert(f_read(&f, data, 3U, &n) == FR_OK && n == 3U);
  assert(memcmp(data, "ram", 3U) == 0);
  assert(f_close(&f) == FR_OK);
  shell("rm", 1, rm_args, true);
  assert(strstr(output, "wrong object type") != NULL);
  shell("rmdir", 1, rmdir_args, true);
  assert(strstr(output, "failed") != NULL);
  shell("rm", 1, rm_file, true);
  assert(output_len == 0U);
  shell("rmdir", 1, rmdir_args, true);
  assert(output_len == 0U);
  shell("rmdir", 1, root, true);
  assert(strstr(output, "root") != NULL);
  shell("rm", 1, reserved, true);
  assert(strstr(output, "reserved") != NULL);
  shell("mkdir", 1, badpath, true);
  assert(strstr(output, "invalid") != NULL);
  assert(f_open(&f, "0:/Long filename.txt", FA_WRITE | FA_CREATE_NEW) == FR_OK);
  assert(f_write(&f, "safe", 4U, &n) == FR_OK && n == 4U);
  assert(f_close(&f) == FR_OK);
  assert(f_stat("0:/Long filename.txt", &info) == FR_OK);
  assert(info.altname[0] != '\0');
  snprintf(alias, sizeof(alias), "ram:/%s", info.altname);
  shell("cp", 3, same_args, true);
  assert(strstr(output, "failed") != NULL);
  assert(f_open(&f, "0:/Long filename.txt", FA_READ) == FR_OK);
  assert(f_read(&f, data, sizeof(data), &n) == FR_OK && n == sizeof(data));
  assert(memcmp(data, "safe", 4U) == 0);
  assert(f_close(&f) == FR_OK);
}

bool imx23_nand_is_bad(IMX23NANDDriver *np, uint32_t block) {
  assert(np == &nand && block >= FIRST_BLOCK &&
         block < FIRST_BLOCK + PHYSICAL_BLOCKS);
  return bad[block - FIRST_BLOCK];
}

int imx23_nand_mark_bad(IMX23NANDDriver *np, uint32_t block) {
  assert(np == &nand && block >= FIRST_BLOCK &&
         block < FIRST_BLOCK + PHYSICAL_BLOCKS);
  if (fail_mark) {
    return IMX23_NAND_ERR_PROG;
  }
  bad[block - FIRST_BLOCK] = true;
  return IMX23_NAND_OK;
}

int imx23_nand_erase_block(IMX23NANDDriver *np, uint32_t block) {
  uint32_t index = block - FIRST_BLOCK;

  assert(np == &nand && block >= FIRST_BLOCK &&
         block < FIRST_BLOCK + PHYSICAL_BLOCKS && !bad[index]);
  memset(flash[index], 0xff, sizeof(flash[index]));
  next_page[index] = 0U;
  erases++;
  return IMX23_NAND_OK;
}

int imx23_nand_pwrite_page(IMX23NANDDriver *np, uint32_t block,
                           uint32_t page, const uint8_t *data) {
  uint32_t index = block - FIRST_BLOCK;

  assert(np == &nand && block >= FIRST_BLOCK &&
         block < FIRST_BLOCK + PHYSICAL_BLOCKS && !bad[index]);
  assert(page < PAGES_PER_BLOCK && page >= next_page[index]);
  assert(page == 0U || (page <= 125U && (page & 1U) != 0U));
  next_page[index] = page + 1U;
  programs++;
  if (fail_program) {
    fail_program = false;
    return IMX23_NAND_ERR_PROG;
  }
  memcpy(flash[index][page], data, PAGE_SIZE);
  return IMX23_NAND_OK;
}

int imx23_nand_pread(IMX23NANDDriver *np, uint32_t block, uint32_t off,
                     uint8_t *data, uint32_t len) {
  uint32_t index = block - FIRST_BLOCK;
  uint32_t page = off / PAGE_SIZE;
  uint32_t page_off = off % PAGE_SIZE;

  assert(np == &nand && block >= FIRST_BLOCK &&
         block < FIRST_BLOCK + PHYSICAL_BLOCKS);
  assert(page < PAGES_PER_BLOCK && len <= PAGE_SIZE - page_off);
  if ((int)(index * PAGES_PER_BLOCK + page) == fail_read_page) {
    return IMX23_NAND_ERR_ECC;
  }
  memcpy(data, flash[index][page] + page_off, len);
  return IMX23_NAND_OK;
}

int main(void) {
  static const uint8_t id[] = {0xecU, 0xd7U, 0xd5U, 0x29U, 0x38U, 0x41U};
  static const MKFS_PARM options = { FM_FAT | FM_SFD, 1U, 0U, 0U, 0U };
  FIL file;
  WORD sector_size;
  UINT n;
  unsigned bad_count = 0U;

  ramfs_disk.storage = ram_storage;
  ramfs_disk.blk_size = 512U;
  ramfs_disk.blk_num = 32768U;
  assert(disk_ioctl(0, GET_SECTOR_SIZE, &sector_size) == RES_OK &&
         sector_size == 512U);
  assert(f_mkfs("0:", &options, format_buffer, sizeof(format_buffer)) == FR_OK);
  assert(f_mount(&ram_fs, "0:", 1U) == FR_OK);
  assert(f_open(&file, "0:/ram.txt", FA_WRITE | FA_CREATE_ALWAYS) == FR_OK);
  assert(f_write(&file, "ram", 3U, &n) == FR_OK && n == 3U);
  assert(f_close(&file) == FR_OK);

  nand.ready = true;
  nand.geo.blocks = FIRST_BLOCK + PHYSICAL_BLOCKS;
  nand.geo.page_size = PAGE_SIZE;
  nand.geo.pages_per_block = PAGES_PER_BLOCK;
  nand.geo.id_len = sizeof(id);
  memcpy(nand.geo.id, id, sizeof(id));
  memset(flash, 0xff, sizeof(flash));
  nand.geo.page_size--;
  assert(nand_dhara_open(&stream, &nand, true) ==
         IMX23_NAND_ERR_PARAM);
  assert(erases == 0U && programs == 0U);
  nand.geo.page_size++;
  assert(nand_dhara_open(&stream, &nand, false) != 0);
  assert(erases == 0U && programs == 0U);
  assert(nand_dhara_open(&stream, &nand, true) == 0);
  assert(erases >= PHYSICAL_BLOCKS);
  assert(nand_dhara_open(&stream, &nand, false) ==
         IMX23_NAND_ERR_PARAM);
  assert(nand_dhara_ready());
  assert(disk_ioctl(1, GET_SECTOR_SIZE, &sector_size) == RES_OK &&
         sector_size == PAGE_SIZE);
  assert(disk_read(1, result, NAND_DHARA_SECTOR_COUNT, 1U) == RES_PARERR);
  assert(disk_write(1, content, NAND_DHARA_SECTOR_COUNT - 1U, 2U) ==
         RES_PARERR);
  assert(f_mkfs("1:", &options, format_buffer, sizeof(format_buffer)) == FR_OK);
  assert(f_mount(&nand_fs, "1:", 1U) == FR_OK);
  test_shell();
  assert(f_mount(NULL, "1:", 0U) == FR_OK);
  nand_dhara_close();

  fail_read_page = 29;
  unsigned before = programs;
  assert(nand_dhara_open(&stream, &nand, false) != 0);
  assert(!nand_dhara_ready() && programs == before);
  fail_read_page = -1;

  for (unsigned round = 0U; round < 100U; round++) {
    assert(nand_dhara_open(&stream, &nand, false) == 0);
    assert(f_mount(&nand_fs, "1:", 1U) == FR_OK);
    for (unsigned i = 0U; i < sizeof(content); i++) {
      content[i] = (uint8_t)(i * 13U + round);
    }
    assert(f_open(&file, "1:/probe.bin", FA_WRITE | FA_CREATE_ALWAYS) == FR_OK);
    if (round == 5U) {
      fail_program = true;
    }
    assert(f_write(&file, content, sizeof(content), &n) == FR_OK &&
           n == sizeof(content));
    assert(f_close(&file) == FR_OK);
    assert(nand_dhara_sync() == 0);
    assert(f_mount(NULL, "1:", 0U) == FR_OK);
    nand_dhara_close();
    assert(nand_dhara_open(&stream, &nand, false) == 0);
    assert(f_mount(&nand_fs, "1:", 1U) == FR_OK);
    assert(f_open(&file, "1:/probe.bin", FA_READ) == FR_OK);
    assert(f_read(&file, result, sizeof(result), &n) == FR_OK &&
           n == sizeof(result));
    assert(memcmp(content, result, sizeof(content)) == 0);
    assert(f_close(&file) == FR_OK);
    assert(f_mount(NULL, "1:", 0U) == FR_OK);
    nand_dhara_close();
  }
  assert(f_open(&file, "0:/ram.txt", FA_READ) == FR_OK);
  assert(f_read(&file, result, 3U, &n) == FR_OK && n == 3U &&
         memcmp(result, "ram", 3U) == 0);
  assert(f_close(&file) == FR_OK);
  for (unsigned i = 0U; i < PHYSICAL_BLOCKS; i++) {
    bad_count += bad[i] ? 1U : 0U;
  }
  assert(!fail_program && bad_count == 1U);

  assert(nand_dhara_open(&stream, &nand, false) == 0);
  fail_program = true;
  fail_mark = true;
  int rc = dhara_bindings_write(&binding, 1U, content, 1U);
  if (rc == 0) {
    rc = nand_dhara_sync();
  }
  assert(rc != 0);
  assert(!nand_dhara_ready() && device_error == IMX23_NAND_ERR_PROG);
  assert(dhara_bindings_write(&binding, 1U, content, 1U) != 0);

  fail_mark = false;
  assert(nand_dhara_open(&stream, &nand, true) == 0);
  dhara_littlefs_t lfs_adapter;
  struct lfs_config cfg = {0};
  lfs_t lfs;
  lfs_file_t lfs_file;
  assert(dhara_littlefs_init(&lfs_adapter, &binding, &cfg, 16U) == 0);
  cfg.cache_size = PAGE_SIZE;
  cfg.lookahead_size = 16U;
  cfg.block_cycles = -1;
  assert(lfs_format(&lfs, &cfg) == 0);
  assert(lfs_mount(&lfs, &cfg) == 0);
  for (unsigned round = 0U; round < 20U; round++) {
    memset(content, (int)round, sizeof(content));
    assert(lfs_file_open(&lfs, &lfs_file, "probe", LFS_O_WRONLY | LFS_O_CREAT |
                         LFS_O_TRUNC) == 0);
    assert(lfs_file_write(&lfs, &lfs_file, content, sizeof(content)) ==
           (lfs_ssize_t)sizeof(content));
    assert(lfs_file_close(&lfs, &lfs_file) == 0);
    assert(lfs_unmount(&lfs) == 0);
    assert(nand_dhara_sync() == 0);
    nand_dhara_close();
    assert(nand_dhara_open(&stream, &nand, false) == 0);
    assert(lfs_mount(&lfs, &cfg) == 0);
    assert(lfs_file_open(&lfs, &lfs_file, "probe", LFS_O_RDONLY) == 0);
    assert(lfs_file_read(&lfs, &lfs_file, result, sizeof(result)) ==
           (lfs_ssize_t)sizeof(result));
    assert(memcmp(content, result, sizeof(content)) == 0);
    assert(lfs_file_close(&lfs, &lfs_file) == 0);
  }
  assert(lfs_unmount(&lfs) == 0);
  assert(nand_dhara_sync() == 0);
  nand_dhara_close();
  return 0;
}
