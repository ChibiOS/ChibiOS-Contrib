/*
    ChibiOS - Copyright (C) 2026 Xael South.

    Licensed under the Apache License, Version 2.0 (the "License");
    you may not use this file except in compliance with the License.
    You may obtain a copy of the License at

        http://www.apache.org/licenses/LICENSE-2.0
*/

#include "gdb_arm.h"

#include <string.h>

_Static_assert(offsetof(gdb_arm_context_t, r[13]) == 52U, "ARM SP offset");
_Static_assert(offsetof(gdb_arm_context_t, r[15]) == 60U, "ARM PC offset");
_Static_assert(offsetof(gdb_arm_context_t, cpsr) == 64U, "ARM CPSR offset");
_Static_assert(sizeof(gdb_arm_context_t) == 68U, "ARM context size");

const char gdb_arm_target_xml[] =
  "<?xml version=\"1.0\"?>"
  "<!DOCTYPE target SYSTEM \"gdb-target.dtd\">"
  "<target><architecture>arm</architecture>"
  "<feature name=\"org.gnu.gdb.arm.core\">"
  "<reg name=\"r0\" bitsize=\"32\"/><reg name=\"r1\" bitsize=\"32\"/>"
  "<reg name=\"r2\" bitsize=\"32\"/><reg name=\"r3\" bitsize=\"32\"/>"
  "<reg name=\"r4\" bitsize=\"32\"/><reg name=\"r5\" bitsize=\"32\"/>"
  "<reg name=\"r6\" bitsize=\"32\"/><reg name=\"r7\" bitsize=\"32\"/>"
  "<reg name=\"r8\" bitsize=\"32\"/><reg name=\"r9\" bitsize=\"32\"/>"
  "<reg name=\"r10\" bitsize=\"32\"/><reg name=\"r11\" bitsize=\"32\"/>"
  "<reg name=\"r12\" bitsize=\"32\"/><reg name=\"sp\" bitsize=\"32\" type=\"data_ptr\"/>"
  "<reg name=\"lr\" bitsize=\"32\"/><reg name=\"pc\" bitsize=\"32\" type=\"code_ptr\"/>"
  "<reg name=\"cpsr\" bitsize=\"32\" regnum=\"25\"/>"
  "</feature></target>";

static void put32(uint8_t *data, uint32_t value) {
  data[0] = (uint8_t)value;
  data[1] = (uint8_t)(value >> 8);
  data[2] = (uint8_t)(value >> 16);
  data[3] = (uint8_t)(value >> 24);
}

static uint32_t get32(const uint8_t *data) {
  return (uint32_t)data[0] | ((uint32_t)data[1] << 8) |
         ((uint32_t)data[2] << 16) | ((uint32_t)data[3] << 24);
}

bool gdb_arm_encode_registers(const gdb_arm_context_t *context,
                              uint8_t *data, size_t capacity) {
  size_t i;
  if (context == NULL || data == NULL || capacity < GDB_ARM_REGISTER_BYTES)
    return false;
  for (i = 0U; i < 16U; i++) put32(data + i * 4U, context->r[i]);
  put32(data + 64U, context->cpsr);
  return true;
}

bool gdb_arm_decode_registers(gdb_arm_context_t *context,
                              const uint8_t *data, size_t size) {
  size_t i;
  if (context == NULL || data == NULL || size != GDB_ARM_REGISTER_BYTES)
    return false;
  for (i = 0U; i < 16U; i++) context->r[i] = get32(data + i * 4U);
  context->cpsr = get32(data + 64U);
  return true;
}

static const uint8_t arm_trap[4] = {0xf0U, 0x00U, 0xf0U, 0xe7U};
static const uint8_t thumb_trap[2] = {0x00U, 0xdeU};

static bool breakpoint_intact(gdb_arm_breakpoints_t *b,
                             const gdb_arm_breakpoint_t *slot) {
  uint8_t current[4];
  const uint8_t *trap = slot->kind == 4U ? arm_trap : thumb_trap;
  return b->read(b->arg, slot->address, current, slot->kind) &&
         memcmp(current, trap, slot->kind) == 0;
}

static bool restore_breakpoint(gdb_arm_breakpoints_t *b,
                               gdb_arm_breakpoint_t *slot) {
  if (!breakpoint_intact(b, slot) ||
      !b->write(b->arg, slot->address, slot->original, slot->kind))
    return false;
  slot->kind = 0U;
  return true;
}

bool gdb_arm_breakpoint_set(gdb_arm_breakpoints_t *b, bool insert,
                            uint64_t address, size_t kind) {
  gdb_arm_breakpoint_t *free_slot = NULL;
  size_t i;
  uint8_t original[4];

  if (b == NULL || b->slots == NULL || b->read == NULL || b->write == NULL ||
      (kind != 2U && kind != 4U) || address > UINT32_MAX ||
      address > UINT32_MAX - (kind - 1U) || (address & (kind - 1U)) != 0U)
    return false;
  if (insert && b->allowed != NULL && !b->allowed(b->arg, address, kind))
    return false;
  for (i = 0U; i < b->count; i++) {
    gdb_arm_breakpoint_t *slot = &b->slots[i];
    if (slot->kind == 0U) {
      if (free_slot == NULL) free_slot = slot;
      continue;
    }
    if (slot->address == address && slot->kind == kind) {
      if (insert) return breakpoint_intact(b, slot);
      return restore_breakpoint(b, slot);
    }
    if (address < (uint64_t)slot->address + slot->kind &&
        slot->address < address + kind) return false;
  }
  if (!insert || free_slot == NULL ||
      !b->read(b->arg, address, original, kind)) return false;
  if (!b->write(b->arg, address, kind == 4U ? arm_trap : thumb_trap, kind))
    return false;
  memcpy(free_slot->original, original, kind);
  free_slot->address = (uint32_t)address;
  free_slot->kind = (uint8_t)kind;
  return true;
}

bool gdb_arm_breakpoint_present(const gdb_arm_breakpoints_t *b,
                                uint32_t address, size_t kind) {
  size_t i;
  if (b == NULL || b->slots == NULL) return false;
  for (i = 0U; i < b->count; i++)
    if (b->slots[i].kind == kind && b->slots[i].kind != 0U &&
        b->slots[i].address == address) return true;
  return false;
}

bool gdb_arm_breakpoint_clear(gdb_arm_breakpoints_t *b) {
  size_t i;
  bool ok = true;
  if (b == NULL || b->slots == NULL || b->read == NULL || b->write == NULL)
    return false;
  for (i = 0U; i < b->count; i++) {
    gdb_arm_breakpoint_t *slot = &b->slots[i];
    if (slot->kind == 0U) continue;
    if (!restore_breakpoint(b, slot)) ok = false;
  }
  return ok;
}

bool gdb_arm_breakpoint_overlay(const gdb_arm_breakpoints_t *b,
                                uint64_t address, uint8_t *data, size_t size) {
  size_t i, j;
  if (b == NULL || b->slots == NULL || (data == NULL && size != 0U) ||
      address > UINT32_MAX || (size != 0U && size - 1U > UINT32_MAX - address))
    return false;
  for (i = 0U; i < b->count; i++) {
    const gdb_arm_breakpoint_t *slot = &b->slots[i];
    for (j = 0U; j < slot->kind; j++) {
      uint64_t byte_address = (uint64_t)slot->address + j;
      if (byte_address >= address && byte_address - address < size)
        data[(size_t)(byte_address - address)] = slot->original[j];
    }
  }
  return true;
}
