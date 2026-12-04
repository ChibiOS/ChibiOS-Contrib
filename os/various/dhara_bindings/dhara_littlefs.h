/*
    ChibiOS - Copyright (C) 2026 Xael South.

    Licensed under the Apache License, Version 2.0 (the "License");
    you may not use this file except in compliance with the License.
    You may obtain a copy of the License at

        http://www.apache.org/licenses/LICENSE-2.0
*/

#ifndef DHARA_LITTLEFS_H
#define DHARA_LITTLEFS_H

#include "dhara_bindings.h"
#include "lfs.h"

typedef struct {
  dhara_bindings_t *binding;
  uint32_t sectors_per_block;
  uint32_t sector_size;
} dhara_littlefs_t;

/* The caller zero-initializes and completes config, including cache sizes and
   lock callbacks when LFS_THREADSAFE is enabled. No formatting is performed. */
int dhara_littlefs_init(dhara_littlefs_t *adapter, dhara_bindings_t *binding,
                        struct lfs_config *config, uint32_t sectors_per_block);

#endif
