/*
    ChibiOS - Copyright (C) 2026 Xael South.

    Licensed under the Apache License, Version 2.0 (the "License");
    you may not use this file except in compliance with the License.
    You may obtain a copy of the License at

        http://www.apache.org/licenses/LICENSE-2.0
*/

#include "dhara_bindings.h"

#include <stddef.h>

static int checked(dhara_bindings_t *binding, int rc) {
  if (rc != 0 || !binding->device_ok(binding->ctx)) {
    binding->ready = false;
    return -1;
  }
  return 0;
}

int dhara_bindings_open(dhara_bindings_t *binding,
                        const struct dhara_nand *nand, uint8_t *journal_buffer,
                        uint8_t gc_ratio, uint32_t sector_count, bool erased,
                        bool (*device_ok)(void *ctx), void *ctx,
                        dhara_error_t *err) {
  int rc;

  if (binding == NULL || nand == NULL || journal_buffer == NULL ||
      device_ok == NULL || sector_count == 0U || binding->ready ||
      nand->log2_page_size >= 31U || nand->log2_ppb >= 31U ||
      nand->num_blocks == 0U ||
      nand->num_blocks > (UINT32_MAX >> nand->log2_ppb)) {
    return -1;
  }
  binding->device_ok = device_ok;
  binding->ctx = ctx;
  binding->sector_count = sector_count;
  dhara_map_init(&binding->map, nand, journal_buffer, gc_ratio);
  rc = dhara_map_resume(&binding->map, err);
  if (!device_ok(ctx) || (!erased && rc != 0) || (erased && rc == 0) ||
      dhara_map_capacity(&binding->map) < sector_count) {
    return -1;
  }
  binding->ready = true;
  return 0;
}

int dhara_bindings_read(dhara_bindings_t *binding, uint32_t sector,
                        uint8_t *data, uint32_t count) {
  dhara_error_t err;
  size_t page_size;

  if (binding == NULL || !binding->ready || data == NULL || count == 0U ||
      sector >= binding->sector_count || count > binding->sector_count - sector) {
    return -1;
  }
  page_size = (size_t)1U << binding->map.journal.nand->log2_page_size;
  while (count-- != 0U) {
    if (checked(binding, dhara_map_read(&binding->map, sector++, data, &err)) != 0) {
      return -1;
    }
    data += page_size;
  }
  return 0;
}

int dhara_bindings_write(dhara_bindings_t *binding, uint32_t sector,
                         const uint8_t *data, uint32_t count) {
  dhara_error_t err;
  size_t page_size;

  if (binding == NULL || !binding->ready || data == NULL || count == 0U ||
      sector >= binding->sector_count || count > binding->sector_count - sector) {
    return -1;
  }
  page_size = (size_t)1U << binding->map.journal.nand->log2_page_size;
  while (count-- != 0U) {
    if (checked(binding, dhara_map_write(&binding->map, sector++, data, &err)) != 0) {
      return -1;
    }
    data += page_size;
  }
  return 0;
}

int dhara_bindings_sync(dhara_bindings_t *binding) {
  dhara_error_t err;

  if (binding == NULL || !binding->ready) return -1;
  return checked(binding, dhara_map_sync(&binding->map, &err));
}

int dhara_bindings_trim(dhara_bindings_t *binding, uint32_t sector,
                        uint32_t count) {
  dhara_error_t err;

  if (binding == NULL || !binding->ready || count == 0U ||
      sector >= binding->sector_count || count > binding->sector_count - sector) {
    return -1;
  }
  while (count-- != 0U) {
    if (checked(binding, dhara_map_trim(&binding->map, sector++, &err)) != 0) {
      return -1;
    }
  }
  return 0;
}

void dhara_bindings_close(dhara_bindings_t *binding) {
  if (binding != NULL) binding->ready = false;
}
