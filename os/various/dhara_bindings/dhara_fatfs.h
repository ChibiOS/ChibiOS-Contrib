/*
    ChibiOS - Copyright (C) 2026 Xael South.

    Licensed under the Apache License, Version 2.0 (the "License");
    you may not use this file except in compliance with the License.
    You may obtain a copy of the License at

        http://www.apache.org/licenses/LICENSE-2.0
*/

#ifndef DHARA_FATFS_H
#define DHARA_FATFS_H

#include "dhara_bindings.h"
#include "ff.h"
#include "diskio.h"

DSTATUS dhara_fatfs_status(const dhara_bindings_t *binding);
DRESULT dhara_fatfs_read(dhara_bindings_t *binding, BYTE *buffer,
                         LBA_t sector, UINT count);
DRESULT dhara_fatfs_write(dhara_bindings_t *binding, const BYTE *buffer,
                          LBA_t sector, UINT count);
DRESULT dhara_fatfs_ioctl(dhara_bindings_t *binding, BYTE cmd, void *buffer);

#endif
