/*
    ChibiOS - Copyright (C) 2026 Xael South.

    Licensed under the Apache License, Version 2.0 (the "License");
    you may not use this file except in compliance with the License.
    You may obtain a copy of the License at

        http://www.apache.org/licenses/LICENSE-2.0
*/

#include "gdb_session.h"

#include <string.h>

bool gdb_session_init(gdb_session_t *s, gdb_target_t *target,
                      gdb_session_send_t send, void *send_arg,
                      uint8_t *packet, size_t packet_capacity,
                      uint8_t *previous, size_t previous_capacity,
                      uint8_t *reply, size_t reply_capacity,
                      uint8_t *frame, size_t frame_capacity) {
  if (s == NULL || target == NULL || target->ops == NULL || send == NULL ||
      packet == NULL || previous == NULL || reply == NULL || frame == NULL ||
      packet_capacity < 3U || previous_capacity < packet_capacity ||
      reply_capacity < packet_capacity || reply_capacity > (SIZE_MAX - 4U) / 2U ||
      frame_capacity < reply_capacity * 2U + 4U) return false;
  memset(s, 0, sizeof(*s));
  gdb_rsp_decoder_init(&s->decoder, packet, packet_capacity);
  s->target = target;
  s->target->packet_size = packet_capacity;
  s->send = send;
  s->send_arg = send_arg;
  s->previous = previous;
  s->reply = reply;
  s->reply_capacity = reply_capacity;
  s->frame = frame;
  s->frame_capacity = frame_capacity;
  return true;
}

static bool send_reply(gdb_session_t *s, const uint8_t *data, size_t n) {
  if (!gdb_rsp_encode(data, n, s->frame, s->frame_capacity, &s->frame_size) ||
      !s->send(s->send_arg, s->frame, s->frame_size)) return false;
  s->awaiting_ack = true;
  return true;
}

gdb_session_event_t gdb_session_feed(gdb_session_t *s, uint8_t byte) {
  gdb_rsp_event_t event;
  gdb_command_action_t action;
  size_t n;

  if (s->closed) return GDB_SESSION_ERROR;
  event = gdb_rsp_decode(&s->decoder, byte);
  if (event == GDB_RSP_NONE) return GDB_SESSION_NONE;
  if (event == GDB_RSP_ACK) {
    if (s->awaiting_ack) {
      s->awaiting_ack = false;
      s->previous_valid = false;
      if (s->pending_detach) {
        s->pending_detach = false;
        s->closed = true;
        return GDB_SESSION_DETACH;
      }
    }
    return GDB_SESSION_NONE;
  }
  if (event == GDB_RSP_NACK) {
    if (!s->awaiting_ack || !s->send(s->send_arg, s->frame, s->frame_size))
      return GDB_SESSION_ERROR;
    return GDB_SESSION_NONE;
  }
  if (event == GDB_RSP_INTERRUPT)
    return s->running ? GDB_SESSION_INTERRUPT : GDB_SESSION_NONE;
  if (event == GDB_RSP_INVALID || event == GDB_RSP_OVERFLOW)
    return s->send(s->send_arg, (const uint8_t *)"-", 1U) ?
           GDB_SESSION_NONE : GDB_SESSION_ERROR;

  if (s->running) return GDB_SESSION_ERROR;
  if (s->awaiting_ack) {
    if (!s->previous_valid || s->previous_size != s->decoder.length ||
        memcmp(s->previous, s->decoder.buffer, s->previous_size) != 0)
      return GDB_SESSION_ERROR;
    if (!s->send(s->send_arg, (const uint8_t *)"+", 1U) ||
        !s->send(s->send_arg, s->frame, s->frame_size))
      return GDB_SESSION_ERROR;
    return GDB_SESSION_NONE;
  }
  if (!s->send(s->send_arg, (const uint8_t *)"+", 1U)) return GDB_SESSION_ERROR;
  memcpy(s->previous, s->decoder.buffer, s->decoder.length);
  s->previous_size = s->decoder.length;
  s->previous_valid = true;
  if (!gdb_target_command(s->target, s->decoder.buffer, s->decoder.length,
                          s->reply, s->reply_capacity, &n, &action))
    return GDB_SESSION_ERROR;
  if (action == GDB_COMMAND_RESUME) {
    s->previous_valid = false;
    s->running = true;
    return GDB_SESSION_RESUME;
  }
  s->pending_detach = action == GDB_COMMAND_DETACH;
  if (s->pending_detach) s->target_detached = true;
  if (!send_reply(s, s->reply, n)) return GDB_SESSION_ERROR;
  return GDB_SESSION_NONE;
}

bool gdb_session_report_stop(gdb_session_t *s, uint8_t signal) {
  uint8_t reply[27];
  size_t size;

  if (!gdb_session_record_stop(s, signal)) return false;
  return gdb_target_stop_reply(s->target, signal, reply, sizeof(reply), &size) &&
         send_reply(s, reply, size);
}

bool gdb_session_record_stop(gdb_session_t *s, uint8_t signal) {
  if (s->closed || !s->running || s->awaiting_ack) return false;
  s->running = false;
  s->target->stop_signal = signal;
  s->previous_valid = false;
  return true;
}

bool gdb_session_close(gdb_session_t *s) {
  if (s->closed) return true;
  if (s->running) return false;
  if (!s->target_detached) {
    if (s->target->ops->detach == NULL ||
        !s->target->ops->detach(s->target->arg)) return false;
    s->target_detached = true;
  }
  s->closed = true;
  return true;
}
