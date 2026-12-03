/*
    ChibiOS - Copyright (C) 2026 Xael South.

    Licensed under the Apache License, Version 2.0 (the "License");
    you may not use this file except in compliance with the License.
    You may obtain a copy of the License at

        http://www.apache.org/licenses/LICENSE-2.0

    Unless required by applicable law or agreed to in writing, software
    distributed under the License is distributed on an "AS IS" BASIS,
    WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
    See the License for the specific language governing permissions and
    limitations under the License.
*/

#ifndef IMX23_DEMO_RAMFS_H
#define IMX23_DEMO_RAMFS_H

#include "hal.h"
#include "lfs.h"

void ramfs_cmd(BaseSequentialStream *chp, int argc, char *argv[]);
void ramfs_cmd_tftp(BaseSequentialStream *chp, int argc, char *argv[]);
void ramfs_copy_lfs(BaseSequentialStream *chp, lfs_t *lfs, bool ram_to_lfs,
                    const char *ram_name, const char *lfs_name, bool force);
void ramfs_sha256sum(BaseSequentialStream *chp, lfs_t *lfs,
                     const char *name, const char *display_name);

/* Sequential reader for consumers such as the NAND boot writer. */
bool ramfs_file_open(BaseSequentialStream *chp, const char *name,
                     uint32_t *size);
int ramfs_file_read(void *ctx, uint32_t offset, uint8_t *buf, uint32_t len);
void ramfs_file_close(void);

#endif
