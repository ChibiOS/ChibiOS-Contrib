/*
    ChibiOS - Copyright (C) 2026 Xael South.

    Licensed under the Apache License, Version 2.0 (the "License");
    you may not use this file except in compliance with the License.
    You may obtain a copy of the License at

        http://www.apache.org/licenses/LICENSE-2.0
*/

#ifndef GDB_TARGET_H
#define GDB_TARGET_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum {
  GDB_THREAD_ITEM,
  GDB_THREAD_END,
  GDB_THREAD_ERROR
} gdb_thread_result_t;

/* Register bytes are in the order and byte order expected by the target GDB.
   Memory and breakpoint operations must reject inaccessible addresses. Failed
   write, breakpoint and detach operations must leave target state unchanged. */
typedef struct {
  bool (*read_registers)(void *arg, uint8_t *data, size_t capacity, size_t *size);
  bool (*write_registers)(void *arg, const uint8_t *data, size_t size);
  bool (*read_memory)(void *arg, uint64_t address, uint8_t *data, size_t size);
  bool (*write_memory)(void *arg, uint64_t address, const uint8_t *data, size_t size);
  bool (*breakpoint)(void *arg, bool insert, uint64_t address, size_t kind);
  /* Validate and prepare only; execution resumes after the handler returns. */
  bool (*prepare_resume)(void *arg, bool step, bool has_address, uint64_t address);
  /* Restore any target state modified during the session. */
  bool (*detach)(void *arg);
  /* Optional thread support. IDs must be nonzero and stable while stopped. */
  gdb_thread_result_t (*thread_at)(void *arg, size_t index, uint64_t *id);
  bool (*current_thread)(void *arg, uint64_t *id);
  /* ID zero selects any thread; UINT64_MAX selects all threads for continue. */
  bool (*select_thread)(void *arg, bool for_continue, uint64_t id);
  bool (*thread_info)(void *arg, uint64_t id, uint8_t *data,
                      size_t capacity, size_t *size);
  /* Optional alternative to read_registers: valid marks available bytes. */
  bool (*read_registers_partial)(void *arg, uint8_t *data, uint8_t *valid,
                                 size_t capacity, size_t *size);
} gdb_target_ops_t;

typedef enum {
  GDB_COMMAND_REPLY,
  GDB_COMMAND_RESUME,
  GDB_COMMAND_DETACH
} gdb_command_action_t;

typedef struct {
  const gdb_target_ops_t *ops;
  void *arg;
  uint8_t *scratch;
  size_t scratch_size;
  size_t packet_size;
  uint8_t stop_signal;
  /* Optional NUL-terminated GDB target description, valid for the session. */
  const char *target_xml;
  size_t thread_cursor;
} gdb_target_t;

/* Without thread callbacks, exposes one stopped execution context. packet_size
   must match the transport's maximum incoming packet payload. Returns false
   only if the reply buffer is too small. RESUME has no reply; DETACH has an OK
   reply which must be sent before closing the transport. */
bool gdb_target_command(gdb_target_t *target, const uint8_t *command,
                        size_t command_size, uint8_t *reply,
                        size_t reply_capacity, size_t *reply_size,
                        gdb_command_action_t *action);
/* Include the stopped thread ID when the target provides current_thread. */
bool gdb_target_stop_reply(gdb_target_t *target, uint8_t signal, uint8_t *reply,
                           size_t capacity, size_t *size);

#endif
