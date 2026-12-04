/*
    ChibiOS - Copyright (C) 2026 Xael South.

    Licensed under the Apache License, Version 2.0 (the "License");
    you may not use this file except in compliance with the License.
    You may obtain a copy of the License at

        http://www.apache.org/licenses/LICENSE-2.0
*/

#ifndef NAND_DIST3_H
#define NAND_DIST3_H

#include <stdint.h>

static inline uint32_t nand_dist3_page(uint32_t page) {
  return page == 0U ? 0U : 2U * page - 1U;
}

#endif
