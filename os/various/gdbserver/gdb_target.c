/*
    ChibiOS - Copyright (C) 2026 Xael South.

    Licensed under the Apache License, Version 2.0 (the "License");
    you may not use this file except in compliance with the License.
    You may obtain a copy of the License at

        http://www.apache.org/licenses/LICENSE-2.0
*/

#include "gdb_target.h"

#include <string.h>

static const char hex[] = "0123456789abcdef";

static int digit(uint8_t c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

static bool number(const uint8_t *s, size_t n, size_t *pos, uint64_t *value) {
  uint64_t v = 0U;
  size_t start = *pos;
  int d;

  while (*pos < n && (d = digit(s[*pos])) >= 0) {
    if (v > (UINT64_MAX - (unsigned)d) / 16U) return false;
    v = v * 16U + (unsigned)d;
    ++*pos;
  }
  *value = v;
  return *pos != start;
}

static bool response(uint8_t *out, size_t cap, size_t *size, const char *text) {
  size_t n = strlen(text);
  if (n > cap) return false;
  memcpy(out, text, n);
  *size = n;
  return true;
}

static bool matches(const uint8_t *s, size_t n, const char *text) {
  size_t len = strlen(text);
  return n == len && memcmp(s, text, len) == 0;
}

static bool unhex(const uint8_t *in, size_t n, uint8_t *out) {
  size_t i;
  int hi, lo;

  if ((n & 1U) != 0U) return false;
  for (i = 0U; i < n; i += 2U) {
    hi = digit(in[i]);
    lo = digit(in[i + 1U]);
    if (hi < 0 || lo < 0) return false;
    out[i / 2U] = (uint8_t)((hi << 4) | lo);
  }
  return true;
}

static bool hex_reply(const uint8_t *in, size_t n, uint8_t *out, size_t cap,
                      size_t *out_size) {
  size_t i;

  if (n > cap / 2U) return false;
  for (i = 0U; i < n; i++) {
    out[2U * i] = (uint8_t)hex[in[i] >> 4];
    out[2U * i + 1U] = (uint8_t)hex[in[i] & 15U];
  }
  *out_size = n * 2U;
  return true;
}

static size_t format_hex(uint64_t value, uint8_t *out) {
  uint8_t digits[16];
  size_t i = sizeof(digits), n;
  do { digits[--i] = (uint8_t)hex[value & 15U]; value >>= 4; } while (value);
  n = sizeof(digits) - i;
  memcpy(out, digits + i, n);
  return n;
}

bool gdb_target_stop_reply(gdb_target_t *t, uint8_t signal, uint8_t *out,
                           size_t cap, size_t *size) {
  uint64_t id;
  uint8_t digits[16];
  size_t n;

  if (t == NULL || t->ops == NULL || out == NULL || size == NULL || cap < 3U)
    return false;
  out[0] = t->ops->current_thread == NULL ? 'S' : 'T';
  out[1] = (uint8_t)hex[signal >> 4];
  out[2] = (uint8_t)hex[signal & 15U];
  *size = 3U;
  if (t->ops->current_thread == NULL) return true;
  if (!t->ops->current_thread(t->arg, &id) || id == 0U || id == UINT64_MAX)
    return false;
  n = format_hex(id, digits);
  if (cap - 3U < 7U + n + 1U) return false;
  memcpy(out + 3U, "thread:", 7U);
  memcpy(out + 10U, digits, n);
  out[10U + n] = ';';
  *size = 11U + n;
  return true;
}

static bool thread_exists(gdb_target_t *t, uint64_t id) {
  size_t i = 0U;
  uint64_t found;
  gdb_thread_result_t result;
  do {
    result = t->ops->thread_at(t->arg, i++, &found);
    if (result == GDB_THREAD_ITEM && found == id) return true;
  } while (result == GDB_THREAD_ITEM && i != 0U);
  return false;
}

static bool thread_list(gdb_target_t *t, uint8_t *out, size_t cap,
                        size_t *out_size) {
  size_t used = 1U;
  uint64_t id;
  gdb_thread_result_t result;

  out[0] = 'm';
  for (;;) {
    uint8_t digits[16];
    size_t n;
    result = t->ops->thread_at(t->arg, t->thread_cursor, &id);
    if ((result != GDB_THREAD_ITEM && result != GDB_THREAD_END) ||
        (result == GDB_THREAD_ITEM && (id == 0U || id == UINT64_MAX)))
      return response(out, cap, out_size, "E01");
    if (result == GDB_THREAD_END) {
      if (used == 1U) out[0] = 'l';
      break;
    }
    n = format_hex(id, digits);
    if (n + (used > 1U ? 1U : 0U) > cap - used) {
      if (used == 1U) return response(out, cap, out_size, "E01");
      break;
    }
    if (used > 1U) out[used++] = ',';
    memcpy(out + used, digits, n);
    used += n;
    if (t->thread_cursor == SIZE_MAX)
      return response(out, cap, out_size, "E01");
    ++t->thread_cursor;
  }
  *out_size = used;
  return true;
}

static bool range(const uint8_t *s, size_t n, size_t *pos, uint64_t *addr,
                  size_t *length) {
  uint64_t count;
  if (!number(s, n, pos, addr) || *pos >= n || s[(*pos)++] != ',' ||
      !number(s, n, pos, &count) || count > SIZE_MAX ||
      (count != 0U && *addr > UINT64_MAX - (count - 1U))) return false;
  *length = (size_t)count;
  return true;
}

bool gdb_target_command(gdb_target_t *t, const uint8_t *cmd, size_t n,
                        uint8_t *out, size_t cap, size_t *out_size,
                        gdb_command_action_t *action) {
  size_t pos, len;
  uint64_t addr;
  bool has_addr;

  *out_size = 0U;
  *action = GDB_COMMAND_REPLY;
  if (n == 0U) return true;
  if (cap < 3U) return false;

  if (n >= 10U && memcmp(cmd, "qSupported", 10U) == 0 &&
      (n == 10U || cmd[10] == ':')) {
    uint8_t buf[sizeof(size_t) * 2U];
    size_t i = sizeof(buf), p = t->packet_size;
    static const char prefix[] = "PacketSize=";
    static const char features[] = ";qXfer:features:read+";
    do { buf[--i] = (uint8_t)hex[p & 15U]; p >>= 4; } while (p != 0U);
    len = sizeof(prefix) - 1U + sizeof(buf) - i;
    if (t->target_xml != NULL) len += sizeof(features) - 1U;
    if (len > cap) return false;
    memcpy(out, prefix, sizeof(prefix) - 1U);
    memcpy(out + sizeof(prefix) - 1U, buf + i, sizeof(buf) - i);
    if (t->target_xml != NULL)
      memcpy(out + len - (sizeof(features) - 1U), features, sizeof(features) - 1U);
    *out_size = len;
    return true;
  }
  if (t->target_xml != NULL) {
    static const char prefix[] = "qXfer:features:read:target.xml:";
    size_t prefix_size = sizeof(prefix) - 1U;
    if (n >= prefix_size && memcmp(cmd, prefix, prefix_size) == 0) {
      uint64_t offset, requested;
      size_t xml_size = strlen(t->target_xml);
      pos = prefix_size;
      if (!number(cmd, n, &pos, &offset) || pos >= n || cmd[pos++] != ',' ||
          !number(cmd, n, &pos, &requested) || pos != n)
        return response(out, cap, out_size, "E01");
      if (offset >= xml_size) {
        out[0] = 'l';
        *out_size = 1U;
        return true;
      }
      len = xml_size - (size_t)offset;
      if (requested < len) len = (size_t)requested;
      if (len > cap - 1U) len = cap - 1U;
      out[0] = (len == xml_size - (size_t)offset) ? 'l' : 'm';
      memcpy(out + 1U, t->target_xml + (size_t)offset, len);
      *out_size = len + 1U;
      return true;
    }
  }
  if (matches(cmd, n, "?")) {
    return gdb_target_stop_reply(t, t->stop_signal, out, cap, out_size);
  }
  if (matches(cmd, n, "qAttached")) return response(out, cap, out_size, "1");
  if (matches(cmd, n, "qC")) {
    uint8_t digits[16];
    if (t->ops->current_thread == NULL)
      return response(out, cap, out_size, "QC1");
    if (!t->ops->current_thread(t->arg, &addr) || addr == 0U ||
        addr == UINT64_MAX) return response(out, cap, out_size, "E01");
    len = format_hex(addr, digits);
    if (len + 2U > cap) return false;
    out[0] = 'Q'; out[1] = 'C';
    memcpy(out + 2U, digits, len);
    *out_size = len + 2U;
    return true;
  }
  if (matches(cmd, n, "qfThreadInfo") || matches(cmd, n, "qsThreadInfo")) {
    if (t->ops->thread_at == NULL)
      return response(out, cap, out_size, cmd[1] == 'f' ? "m1" : "l");
    if (cmd[1] == 'f') t->thread_cursor = 0U;
    return thread_list(t, out, cap, out_size);
  }
  if (n > 17U && memcmp(cmd, "qThreadExtraInfo,", 17U) == 0 &&
      t->ops->thread_info != NULL) {
    pos = 17U;
    len = 0U;
    if (!number(cmd, n, &pos, &addr) || pos != n ||
        !t->ops->thread_info(t->arg, addr, t->scratch, t->scratch_size, &len) ||
        len > t->scratch_size || len > cap / 2U)
      return response(out, cap, out_size, "E01");
    return hex_reply(t->scratch, len, out, cap, out_size);
  }
  if (n >= 3U && cmd[0] == 'H' && (cmd[1] == 'g' || cmd[1] == 'c') &&
      t->ops->select_thread != NULL) {
    pos = 2U;
    if (cmd[pos] == '-' && n == 4U && cmd[pos + 1U] == '1' && cmd[1] == 'c')
      addr = UINT64_MAX;
    else if (!number(cmd, n, &pos, &addr) || pos != n || addr == UINT64_MAX)
      return response(out, cap, out_size, "E01");
    return response(out, cap, out_size,
                    t->ops->select_thread(t->arg, cmd[1] == 'c', addr) ?
                    "OK" : "E01");
  }
  if (n >= 2U && cmd[0] == 'T' && t->ops->thread_at != NULL) {
    pos = 1U;
    if (!number(cmd, n, &pos, &addr) || pos != n || addr == 0U ||
        !thread_exists(t, addr)) return response(out, cap, out_size, "E01");
    return response(out, cap, out_size, "OK");
  }
  if (matches(cmd, n, "Hg0") || matches(cmd, n, "Hg1") ||
      matches(cmd, n, "Hc0") || matches(cmd, n, "Hc1") ||
      matches(cmd, n, "Hc-1") || matches(cmd, n, "T1"))
    return response(out, cap, out_size, "OK");
  if (cmd[0] == 'H' || cmd[0] == 'T') return response(out, cap, out_size, "E01");

  if (matches(cmd, n, "g")) {
    len = 0U;
    if (t->ops->read_registers_partial != NULL) {
      size_t max = t->scratch_size / 2U;
      uint8_t *valid = t->scratch + max;
      size_t i;
      if (!t->ops->read_registers_partial(t->arg, t->scratch, valid, max, &len) ||
          len > max || len > cap / 2U)
        return response(out, cap, out_size, "E01");
      for (i = 0U; i < len; i++) {
        out[2U * i] = valid[i] ? (uint8_t)hex[t->scratch[i] >> 4] : 'x';
        out[2U * i + 1U] = valid[i] ? (uint8_t)hex[t->scratch[i] & 15U] : 'x';
      }
      *out_size = 2U * len;
      return true;
    }
    if (t->ops->read_registers == NULL) return response(out, cap, out_size, "E01");
    if (!t->ops->read_registers(t->arg, t->scratch, t->scratch_size, &len) ||
        len > t->scratch_size || len > cap / 2U)
      return response(out, cap, out_size, "E01");
    return hex_reply(t->scratch, len, out, cap, out_size);
  }
  if (cmd[0] == 'G') {
    if (t->ops->write_registers == NULL) return response(out, cap, out_size, "E01");
    len = n - 1U;
    if ((len & 1U) != 0U || len / 2U > t->scratch_size ||
        !unhex(cmd + 1U, len, t->scratch) ||
        !t->ops->write_registers(t->arg, t->scratch, len / 2U))
      return response(out, cap, out_size, "E01");
    return response(out, cap, out_size, "OK");
  }
  if (cmd[0] == 'm' || cmd[0] == 'M') {
    bool write = cmd[0] == 'M';
    if ((write && t->ops->write_memory == NULL) ||
        (!write && t->ops->read_memory == NULL))
      return response(out, cap, out_size, "E01");
    pos = 1U;
    if (!range(cmd, n, &pos, &addr, &len) || len > t->scratch_size)
      return response(out, cap, out_size, "E01");
    if (write) {
      if (pos >= n || cmd[pos++] != ':' || len > (n - pos) / 2U ||
          (n - pos) != len * 2U || !unhex(cmd + pos, n - pos, t->scratch) ||
          !t->ops->write_memory(t->arg, addr, t->scratch, len))
        return response(out, cap, out_size, "E01");
      return response(out, cap, out_size, "OK");
    }
    if (pos != n || len > cap / 2U ||
        !t->ops->read_memory(t->arg, addr, t->scratch, len))
      return response(out, cap, out_size, "E01");
    return hex_reply(t->scratch, len, out, cap, out_size);
  }
  if (cmd[0] == 'Z' || cmd[0] == 'z') {
    if (n < 3U || cmd[1] != '0') return true;
    if (cmd[2] != ',' || t->ops->breakpoint == NULL) return true;
    pos = 3U;
    if (!range(cmd, n, &pos, &addr, &len) || pos != n ||
        !t->ops->breakpoint(t->arg, cmd[0] == 'Z', addr, len))
      return response(out, cap, out_size, "E01");
    return response(out, cap, out_size, "OK");
  }
  if (cmd[0] == 'c' || cmd[0] == 's') {
    if (t->ops->prepare_resume == NULL) return response(out, cap, out_size, "E01");
    pos = 1U;
    has_addr = pos != n;
    addr = 0U;
    if ((has_addr && (!number(cmd, n, &pos, &addr) || pos != n)) ||
        !t->ops->prepare_resume(t->arg, cmd[0] == 's', has_addr, addr))
      return response(out, cap, out_size, "E01");
    *action = GDB_COMMAND_RESUME;
    return true;
  }
  if (matches(cmd, n, "D")) {
    if (t->ops->detach == NULL || !t->ops->detach(t->arg))
      return response(out, cap, out_size, "E01");
    if (!response(out, cap, out_size, "OK")) return false;
    *action = GDB_COMMAND_DETACH;
    return true;
  }
  return true;
}
