/*
    ChibiOS - Copyright (C) 2026 Xael South.

    Licensed under the Apache License, Version 2.0 (the "License");
    you may not use this file except in compliance with the License.
    You may obtain a copy of the License at

        http://www.apache.org/licenses/LICENSE-2.0
*/

#ifndef GDB_RSP_H
#define GDB_RSP_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum {
  GDB_RSP_NONE,
  GDB_RSP_PACKET,
  GDB_RSP_ACK,
  GDB_RSP_NACK,
  GDB_RSP_INTERRUPT,
  GDB_RSP_INVALID,
  GDB_RSP_OVERFLOW
} gdb_rsp_event_t;

typedef struct {
  uint8_t *buffer;
  size_t capacity;
  size_t length;
  uint8_t checksum;
  uint8_t received_checksum;
  unsigned state;
  bool escaped;
  bool overflow;
  bool invalid;
} gdb_rsp_decoder_t;

/* PACKET leaves the decoded payload in buffer[0..length); the caller owns it.
   INVALID and OVERFLOW require a negative acknowledgement in ack mode.
   Incoming run-length encoding is rejected rather than expanded. */
void gdb_rsp_decoder_init(gdb_rsp_decoder_t *decoder, uint8_t *buffer,
                          size_t capacity);
gdb_rsp_event_t gdb_rsp_decode(gdb_rsp_decoder_t *decoder, uint8_t byte);
bool gdb_rsp_encode(const uint8_t *payload, size_t length, uint8_t *output,
                    size_t capacity, size_t *written);

#endif
