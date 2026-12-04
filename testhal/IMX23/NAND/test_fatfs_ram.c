#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "../../../demos/IMX23/RT-IMX23-HELLO/fatfs_ramdisk.c"

RamDisk ramfs_disk;
static uint8_t storage[512U * 32768U];
static uint8_t work[4096];
static FATFS fs;

int main(void) {
  static const MKFS_PARM options = { FM_FAT | FM_SFD, 1U, 0U, 0U, 0U };
  FIL file;
  WORD sector_size;
  UINT count;
  char data[4];

  ramfs_disk.storage = storage;
  ramfs_disk.blk_size = 512U;
  ramfs_disk.blk_num = sizeof(storage) / 512U;
  assert(disk_ioctl(0, GET_SECTOR_SIZE, &sector_size) == RES_OK);
  assert(sector_size == 512U);
  assert(disk_status(1) & STA_NOINIT);
  assert(f_mkfs("0:", &options, work, sizeof(work)) == FR_OK);
  assert(f_mount(&fs, "0:", 1U) == FR_OK);
  assert(f_open(&file, "0:/test.txt", FA_WRITE | FA_CREATE_NEW) == FR_OK);
  assert(f_write(&file, "test", 4U, &count) == FR_OK && count == 4U);
  assert(f_close(&file) == FR_OK);
  assert(f_open(&file, "0:/test.txt", FA_READ) == FR_OK);
  assert(f_read(&file, data, sizeof(data), &count) == FR_OK && count == 4U);
  assert(memcmp(data, "test", 4U) == 0);
  assert(f_close(&file) == FR_OK);
  return 0;
}
