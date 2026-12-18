/*
    ChibiOS - Copyright (C) 2026 Xael South.

    Licensed under the Apache License, Version 2.0 (the "License");
    you may not use this file except in compliance with the License.
    You may obtain a copy of the License at

        http://www.apache.org/licenses/LICENSE-2.0
*/

#include "gdb_arm.h"

_Static_assert(offsetof(gdb_arm_context_t, r[13]) == 52U, "ARM SP offset");
_Static_assert(offsetof(gdb_arm_context_t, r[15]) == 60U, "ARM PC offset");
_Static_assert(offsetof(gdb_arm_context_t, cpsr) == 64U, "ARM CPSR offset");
_Static_assert(sizeof(gdb_arm_context_t) == 68U, "ARM context size");

extern const uint32_t gdb_arm_capture_test_trap;
extern const uint32_t gdb_arm_privileged_capture_test_trap;
extern const uint16_t gdb_arm_thumb_capture_test_trap;
uintptr_t gdb_arm_capture_expected_sp;
uint32_t gdb_arm_privileged_saved_lr;
uint32_t gdb_arm_privileged_original_cpsr;
uint32_t gdb_arm_privileged_expected_mode;
uint32_t gdb_arm_privileged_saved_fiq[5];
static uint32_t saved_cpsr;
static bool captured;

bool gdb_arm_undefined_handler(gdb_arm_context_t *context) {
  unsigned i;
  bool valid = true;
  bool thumb = context->r[15] == (uintptr_t)&gdb_arm_thumb_capture_test_trap;
  bool privileged = context->r[15] ==
                    (uintptr_t)&gdb_arm_privileged_capture_test_trap;

  if (!thumb && !privileged &&
      context->r[15] != (uintptr_t)&gdb_arm_capture_test_trap)
    return false;
  for (i = 0U; i < 13U; i++) {
    if (context->r[i] != 0x10U + i) valid = false;
  }
  if (context->r[13] != gdb_arm_capture_expected_sp ||
      context->r[14] != 0x5eU ||
      (context->cpsr & 0xf000003fU) !=
          (privileged ? (0x60000000U | gdb_arm_privileged_expected_mode) :
           thumb ? 0x6000003fU : 0x6000001fU) ||
      (privileged && (context->cpsr & 0xc0U) != 0xc0U)) valid = false;
  captured = valid;
  saved_cpsr = context->cpsr;
  context->r[0] = 0x42U;
  context->r[7] = 0x77U;
  context->r[14] = 0x6fU;
  context->r[15] += thumb ? 2U : 4U;
  context->cpsr = (context->cpsr & ~0xf0000000U) | 0x80000000U;
  return true;
}

bool gdb_arm_capture_test_check(const uint32_t *regs, uint32_t cpsr,
                                uintptr_t sp) {
  unsigned i;

  if (!captured || sp != gdb_arm_capture_expected_sp ||
      regs[0] != 0x42U || regs[7] != 0x77U || regs[13] != 0x6fU ||
      (cpsr & 0xf0000000U) != 0x80000000U ||
      (cpsr & 0xffU) != (saved_cpsr & 0xffU)) return false;
  for (i = 1U; i < 13U; i++) {
    if (i != 7U && regs[i] != 0x10U + i) return false;
  }
  return true;
}

bool gdb_arm_thumb_capture_test_check(const uint32_t *saved, uint32_t cpsr,
                                      uintptr_t sp) {
  uint32_t regs[14];
  unsigned i;

  for (i = 0U; i < 8U; i++) regs[i] = saved[i + 6U];
  for (i = 0U; i < 5U; i++) regs[i + 8U] = saved[i];
  regs[13] = saved[5];
  /* The test switches back to ARM to call the checker. */
  return gdb_arm_capture_test_check(regs, cpsr | 0x20U, sp);
}
