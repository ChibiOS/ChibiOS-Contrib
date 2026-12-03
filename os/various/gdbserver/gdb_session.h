/*
    ChibiOS - Copyright (C) 2026 Xael South.

    Licensed under the Apache License, Version 2.0 (the "License");
    you may not use this file except in compliance with the License.
    You may obtain a copy of the License at

        http://www.apache.org/licenses/LICENSE-2.0
*/

#ifndef GDB_SESSION_H
#define GDB_SESSION_H

#include "gdb_rsp.h"
#include "gdb_target.h"

typedef enum {
  GDB_SESSION_NONE,
  GDB_SESSION_RESUME,
  GDB_SESSION_INTERRUPT,
  GDB_SESSION_DETACH,
  GDB_SESSION_ERROR
} gdb_session_event_t;

/* The transport must either write every byte, in order, or return false. */
typedef bool (*gdb_session_send_t)(void *arg, const uint8_t *data, size_t size);

typedef struct {
  gdb_rsp_decoder_t decoder;
  gdb_target_t *target;
  gdb_session_send_t send;
  void *send_arg;
  uint8_t *previous;
  size_t previous_size;
  uint8_t *reply;
  size_t reply_capacity;
  uint8_t *frame;
  size_t frame_capacity;
  size_t frame_size;
  bool awaiting_ack;
  bool previous_valid;
  bool pending_detach;
  bool running;
  bool target_detached;
  bool closed;
} gdb_session_t;

/* All buffers must be distinct and remain valid for the session. previous and
   reply must each hold packet_capacity bytes; frame must hold the worst-case
   escaped reply. A failed initialization leaves the session unusable. */
bool gdb_session_init(gdb_session_t *session, gdb_target_t *target,
                      gdb_session_send_t send, void *send_arg,
                      uint8_t *packet, size_t packet_capacity,
                      uint8_t *previous, size_t previous_capacity,
                      uint8_t *reply, size_t reply_capacity,
                      uint8_t *frame, size_t frame_capacity);
gdb_session_event_t gdb_session_feed(gdb_session_t *session, uint8_t byte);
/* Call after a resumed target stops, before accepting further commands.
   The stopped state is recorded even if sending the notification fails. */
bool gdb_session_report_stop(gdb_session_t *session, uint8_t signal);
/* Record an already-stopped target without sending, e.g. after disconnect.
   The caller must actually stop all target execution before calling this. */
bool gdb_session_record_stop(gdb_session_t *session, uint8_t signal);
/* Clean up after a transport disconnect or error. The caller must first stop
   a running target and report the stop, even if its notification cannot be
   delivered. Returns false if the target is still running or cleanup fails;
   the caller can retry. Successful cleanup makes the session unusable. The
   detach hook is not called again if a D command already succeeded. */
bool gdb_session_close(gdb_session_t *session);

#endif
