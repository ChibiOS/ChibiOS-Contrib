/*
    ChibiOS - Copyright (C) 2026 Xael South.

    Licensed under the Apache License, Version 2.0 (the "License");
    you may not use this file except in compliance with the License.
    You may obtain a copy of the License at

        http://www.apache.org/licenses/LICENSE-2.0
*/

#ifndef DHARA_BINDINGS_H
#define DHARA_BINDINGS_H

#include <stdbool.h>
#include <stdint.h>
#include "dhara/map.h"

typedef struct {
  struct dhara_map map;
  uint32_t sector_count;
  bool ready;
  bool (*device_ok)(void *ctx);
  void *ctx;
} dhara_bindings_t;

/* Zero-initialize before first use. Set erased only after erasing the entire
   partition; callers must synchronize before closing. */
int dhara_bindings_open(dhara_bindings_t *binding,
                        const struct dhara_nand *nand, uint8_t *journal_buffer,
                        uint8_t gc_ratio, uint32_t sector_count, bool erased,
                        bool (*device_ok)(void *ctx), void *ctx,
                        dhara_error_t *err);
int dhara_bindings_read(dhara_bindings_t *binding, uint32_t sector,
                        uint8_t *data, uint32_t count);
int dhara_bindings_write(dhara_bindings_t *binding, uint32_t sector,
                         const uint8_t *data, uint32_t count);
int dhara_bindings_trim(dhara_bindings_t *binding, uint32_t sector,
                        uint32_t count);
int dhara_bindings_sync(dhara_bindings_t *binding);
void dhara_bindings_close(dhara_bindings_t *binding);

#endif
