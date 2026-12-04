/*
    ChibiOS - Copyright (C) 2026 Xael South.

    Licensed under the Apache License, Version 2.0 (the "License");
    you may not use this file except in compliance with the License.
    You may obtain a copy of the License at

        http://www.apache.org/licenses/LICENSE-2.0
*/

#ifndef NAND_REMAP_TEST_H
#define NAND_REMAP_TEST_H

#include "imx23_gpmi_nand.h"
#include "nand_lfs.h"

int nand_remap_test_mount(nand_lfs_t *volume, IMX23NANDDriver *nand,
                          bool format);
int nand_remap_test_scan(BaseSequentialStream *chp, IMX23NANDDriver *nand);

#endif
