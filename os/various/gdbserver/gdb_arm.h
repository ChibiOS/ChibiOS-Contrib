/*
    ChibiOS - Copyright (C) 2026 Xael South.

    Licensed under the Apache License, Version 2.0 (the "License");
    you may not use this file except in compliance with the License.
    You may obtain a copy of the License at

        http://www.apache.org/licenses/LICENSE-2.0
*/

#ifndef GDB_ARM_H
#define GDB_ARM_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define GDB_ARM_REGISTER_BYTES 68U

typedef struct {
  uint32_t r[16];
  uint32_t cpsr;
} gdb_arm_context_t;

/* GDB target description for a little-endian ARM core without an FPU. */
extern const char gdb_arm_target_xml[];

/* Decode only updates the saved context; the exception adapter must validate
   the mode, instruction state and addresses before restoring it. */
bool gdb_arm_encode_registers(const gdb_arm_context_t *context,
                              uint8_t *data, size_t capacity);
bool gdb_arm_decode_registers(gdb_arm_context_t *context,
                              const uint8_t *data, size_t size);

typedef bool (*gdb_arm_read_memory_t)(void *arg, uint64_t address,
                                      uint8_t *data, size_t size);
/* Writes must be atomic on failure and synchronize the instruction stream. */
typedef bool (*gdb_arm_write_code_t)(void *arg, uint64_t address,
                                     const uint8_t *data, size_t size);
typedef bool (*gdb_arm_breakpoint_allowed_t)(void *arg, uint64_t address,
                                             size_t size);

typedef struct {
  uint32_t address;
  uint8_t original[4];
  uint8_t kind;
} gdb_arm_breakpoint_t;

typedef struct {
  gdb_arm_breakpoint_t *slots;
  size_t count;
  gdb_arm_read_memory_t read;
  gdb_arm_write_code_t write;
  void *arg;
  gdb_arm_breakpoint_allowed_t allowed;
} gdb_arm_breakpoints_t;

/* Slots must initially be zeroed and remain valid until all traps are removed.
   The caller must stop execution and serialize access while changing traps.
   Initialize allowed to NULL when no policy is needed. If provided, it
   rejects insertions into protected code; it is not consulted during removal
   so cleanup can still restore existing traps.
   A target must protect all code used by its stopped exception path. */
bool gdb_arm_breakpoint_set(gdb_arm_breakpoints_t *breakpoints, bool insert,
                            uint64_t address, size_t kind);
bool gdb_arm_breakpoint_present(const gdb_arm_breakpoints_t *breakpoints,
                                uint32_t address, size_t kind);
/* On failure, already restored slots remain removed; call again to retry. */
bool gdb_arm_breakpoint_clear(gdb_arm_breakpoints_t *breakpoints);
/* Replace trap bytes in a successful memory read with saved instructions. */
bool gdb_arm_breakpoint_overlay(const gdb_arm_breakpoints_t *breakpoints,
                                uint64_t address, uint8_t *data, size_t size);

/* Optional ARMv5 undefined-instruction entry for USR, SYS, FIQ, IRQ, SVC and
   ABT contexts.
   The caller must provide an adequately sized UND stack and connect the
   vector to this entry. IRQ and FIQ are masked until exception return.
   The handler must reject unrelated exceptions and validate any changed
   registers and addresses before returning true. False invokes the platform's
   _unhandled_exception handler. Nested exceptions are not supported. */
void gdb_arm_undefined_entry(void);
bool gdb_arm_undefined_handler(gdb_arm_context_t *context);

#endif
