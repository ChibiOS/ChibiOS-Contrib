#ifndef TEST_FATFS_RAMDISK_H
#define TEST_FATFS_RAMDISK_H

typedef struct {
  uint8_t *storage;
  uint32_t blk_size;
  uint32_t blk_num;
} RamDisk;

#define BLK_READY 1
#define blkGetDriverState(disk) ((disk)->storage != NULL ? BLK_READY : 0)
#define blkIsWriteProtected(disk) false
#define blkSync(disk) false

static bool blkRead(RamDisk *disk, uint32_t sector, uint8_t *data,
                    uint32_t count) {
  memcpy(data, disk->storage + sector * disk->blk_size, count * disk->blk_size);
  return false;
}

static bool blkWrite(RamDisk *disk, uint32_t sector, const uint8_t *data,
                     uint32_t count) {
  memcpy(disk->storage + sector * disk->blk_size, data, count * disk->blk_size);
  return false;
}
#endif
