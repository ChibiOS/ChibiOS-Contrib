/*
    ChibiOS - Copyright (C) 2026 Xael South.

    Licensed under the Apache License, Version 2.0 (the "License");
    you may not use this file except in compliance with the License.
    You may obtain a copy of the License at

        http://www.apache.org/licenses/LICENSE-2.0
*/

#ifndef NAND_DHARA_H
#define NAND_DHARA_H

#include "hal.h"
#include "imx23_gpmi_nand.h"
#include "dhara_bindings.h"

#define NAND_DHARA_SECTOR_SIZE  4096U
#define NAND_DHARA_SECTOR_COUNT 1536U

int nand_dhara_open(BaseSequentialStream *chp, IMX23NANDDriver *nand,
                         bool format);
bool nand_dhara_ready(void);
dhara_bindings_t *nand_dhara_binding(void);
int nand_dhara_sync(void);
void nand_dhara_close(void);

#endif
