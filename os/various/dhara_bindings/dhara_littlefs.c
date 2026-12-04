/*
    ChibiOS - Copyright (C) 2026 Xael South.

    Licensed under the Apache License, Version 2.0 (the "License");
    you may not use this file except in compliance with the License.
    You may obtain a copy of the License at

        http://www.apache.org/licenses/LICENSE-2.0
*/

#include "dhara_littlefs.h"

#include <stddef.h>

static bool valid_range(const struct lfs_config *config, lfs_block_t block,
                        lfs_off_t off, lfs_size_t size, const void *buffer) {
  dhara_littlefs_t *adapter = config->context;

  return adapter != NULL && block < config->block_count &&
         off <= config->block_size && size <= config->block_size - off &&
         off % adapter->sector_size == 0U && size != 0U &&
         size % adapter->sector_size == 0U && buffer != NULL;
}

static int lfs_read_sector(const struct lfs_config *config, lfs_block_t block,
                           lfs_off_t off, void *buffer, lfs_size_t size) {
  dhara_littlefs_t *adapter = config->context;

  if (!valid_range(config, block, off, size, buffer)) return LFS_ERR_INVAL;
  return dhara_bindings_read(adapter->binding,
      block * adapter->sectors_per_block + off / adapter->sector_size,
      buffer, size / adapter->sector_size) == 0 ? 0 : LFS_ERR_IO;
}

static int lfs_prog_sector(const struct lfs_config *config, lfs_block_t block,
                           lfs_off_t off, const void *buffer, lfs_size_t size) {
  dhara_littlefs_t *adapter = config->context;

  if (!valid_range(config, block, off, size, buffer)) return LFS_ERR_INVAL;
  return dhara_bindings_write(adapter->binding,
      block * adapter->sectors_per_block + off / adapter->sector_size,
      buffer, size / adapter->sector_size) == 0 ? 0 : LFS_ERR_IO;
}

static int lfs_erase_block(const struct lfs_config *config, lfs_block_t block) {
  dhara_littlefs_t *adapter = config->context;

  if (adapter == NULL || block >= config->block_count) return LFS_ERR_INVAL;
  return dhara_bindings_trim(adapter->binding, block * adapter->sectors_per_block,
                             adapter->sectors_per_block) == 0 ? 0 : LFS_ERR_IO;
}

static int lfs_sync_map(const struct lfs_config *config) {
  dhara_littlefs_t *adapter = config->context;

  return adapter != NULL && dhara_bindings_sync(adapter->binding) == 0 ?
         0 : LFS_ERR_IO;
}

int dhara_littlefs_init(dhara_littlefs_t *adapter, dhara_bindings_t *binding,
                        struct lfs_config *config, uint32_t sectors_per_block) {
  uint32_t sector_size;

  if (adapter == NULL || binding == NULL || !binding->ready || config == NULL ||
      sectors_per_block == 0U || binding->sector_count / sectors_per_block < 2U) {
    return LFS_ERR_INVAL;
  }
  sector_size = 1U << binding->map.journal.nand->log2_page_size;
  if (sectors_per_block > UINT32_MAX / sector_size) return LFS_ERR_INVAL;
  adapter->binding = binding;
  adapter->sectors_per_block = sectors_per_block;
  adapter->sector_size = sector_size;
  config->context = adapter;
  config->read = lfs_read_sector;
  config->prog = lfs_prog_sector;
  config->erase = lfs_erase_block;
  config->sync = lfs_sync_map;
  config->read_size = sector_size;
  config->prog_size = sector_size;
  config->block_size = sector_size * sectors_per_block;
  config->block_count = binding->sector_count / sectors_per_block;
  return 0;
}
