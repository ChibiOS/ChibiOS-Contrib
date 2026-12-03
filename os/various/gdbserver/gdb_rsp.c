/*
    ChibiOS - Copyright (C) 2026 Xael South.

    Licensed under the Apache License, Version 2.0 (the "License");
    you may not use this file except in compliance with the License.
    You may obtain a copy of the License at

        http://www.apache.org/licenses/LICENSE-2.0
*/

#include "gdb_rsp.h"

enum { RSP_IDLE, RSP_PAYLOAD, RSP_CHECKSUM_HIGH, RSP_CHECKSUM_LOW };

static int hex_value(uint8_t c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

void gdb_rsp_decoder_init(gdb_rsp_decoder_t *decoder, uint8_t *buffer,
                          size_t capacity) {
  decoder->buffer = buffer;
  decoder->capacity = capacity;
  decoder->length = 0U;
  decoder->checksum = 0U;
  decoder->received_checksum = 0U;
  decoder->state = RSP_IDLE;
  decoder->escaped = false;
  decoder->overflow = false;
  decoder->invalid = false;
}

gdb_rsp_event_t gdb_rsp_decode(gdb_rsp_decoder_t *d, uint8_t byte) {
  int value;

  if (d->state == RSP_IDLE) {
    if (byte == '+') return GDB_RSP_ACK;
    if (byte == '-') return GDB_RSP_NACK;
    if (byte == 3U) return GDB_RSP_INTERRUPT;
    if (byte == '$') {
      d->length = 0U;
      d->checksum = 0U;
      d->escaped = false;
      d->overflow = false;
      d->invalid = false;
      d->state = RSP_PAYLOAD;
    }
    return GDB_RSP_NONE;
  }

  if (d->state == RSP_PAYLOAD) {
    if (!d->escaped && byte == '$') {
      d->length = 0U;
      d->checksum = 0U;
      d->overflow = false;
      d->invalid = false;
      return GDB_RSP_NONE;
    }
    if (!d->escaped && byte == '#') {
      d->state = RSP_CHECKSUM_HIGH;
      return GDB_RSP_NONE;
    }
    d->checksum = (uint8_t)(d->checksum + byte);
    if (!d->escaped && byte == '}') {
      d->escaped = true;
      return GDB_RSP_NONE;
    }
    if (!d->escaped && byte == '*') d->invalid = true;
    if (d->escaped) {
      byte ^= 0x20U;
      d->escaped = false;
    }
    if (d->length < d->capacity) d->buffer[d->length++] = byte;
    else d->overflow = true;
    return GDB_RSP_NONE;
  }

  value = hex_value(byte);
  if (value < 0) {
    d->state = RSP_IDLE;
    return GDB_RSP_INVALID;
  }
  if (d->state == RSP_CHECKSUM_HIGH) {
    d->received_checksum = (uint8_t)(value << 4);
    d->state = RSP_CHECKSUM_LOW;
    return GDB_RSP_NONE;
  }
  d->state = RSP_IDLE;
  d->received_checksum |= (uint8_t)value;
  if (d->checksum != d->received_checksum || d->invalid) return GDB_RSP_INVALID;
  if (d->overflow) return GDB_RSP_OVERFLOW;
  return GDB_RSP_PACKET;
}

bool gdb_rsp_encode(const uint8_t *payload, size_t length, uint8_t *output,
                    size_t capacity, size_t *written) {
  static const uint8_t hex[] = "0123456789abcdef";
  size_t i, required = 4U, pos = 0U;
  uint8_t checksum = 0U;

  *written = 0U;
  for (i = 0U; i < length; i++) {
    size_t n = (payload[i] == '$' || payload[i] == '#' ||
                payload[i] == '}' || payload[i] == '*') ? 2U : 1U;
    if (required > SIZE_MAX - n) return false;
    required += n;
  }
  if (required > capacity) return false;
  output[pos++] = '$';
  for (i = 0U; i < length; i++) {
    uint8_t c = payload[i];
    if (c == '$' || c == '#' || c == '}' || c == '*') {
      output[pos++] = '}';
      checksum = (uint8_t)(checksum + '}');
      c ^= 0x20U;
    }
    output[pos++] = c;
    checksum = (uint8_t)(checksum + c);
  }
  output[pos++] = '#';
  output[pos++] = hex[checksum >> 4];
  output[pos++] = hex[checksum & 15U];
  *written = pos;
  return true;
}
