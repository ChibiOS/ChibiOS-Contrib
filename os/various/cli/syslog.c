/*
    ChibiOS - Copyright (C) 2026 Xael South.

    Licensed under the Apache License, Version 2.0 (the "License");
    you may not use this file except in compliance with the License.
    You may obtain a copy of the License at

        http://www.apache.org/licenses/LICENSE-2.0
*/

#include <string.h>

#include "syslog.h"
#include "chprintf.h"
#include "lwip/api.h"

#define CONSOLE_QUEUE_SIZE 2048U
#define CONSOLE_FLUSH_MARK 256
#define LOG_RECORD_SIZE 192U
#define LOG_HISTORY_SIZE 32U
#define LOG_QUEUE_SIZE 16U
#define SYSLOG_PORT 514U

typedef struct {
  unsigned severity;
  uint32_t sequence;
  char text[LOG_RECORD_SIZE];
} log_record_t;

static BaseSequentialStream *console_device;
static bool (*console_flush_device)(void);
static mailbox_t console_queue;
static msg_t console_queue_storage[CONSOLE_QUEUE_SIZE];
static semaphore_t console_flushed;
static mutex_t console_flush_mutex;
static THD_WORKING_AREA(console_wa, 1024);
static THD_WORKING_AREA(forward_wa, 2048);
static mutex_t log_mutex;
static semaphore_t forward_available;
static log_record_t history[LOG_HISTORY_SIZE];
static log_record_t pending[LOG_QUEUE_SIZE];
static unsigned history_head, history_count, pending_head, pending_count;
static uint32_t history_overwritten, forward_dropped, forward_failed;
static uint32_t forward_skipped, truncated, console_failed;
static uint32_t log_sequence;
static bool console_flush_ok;
static ip4_addr_t log_server;
static bool network_ready;

static size_t console_write(void *instance, const uint8_t *data, size_t n) {
  size_t i;
  (void)instance;
  for (i = 0U; i < n; i++) {
    if (chMBPostTimeout(&console_queue, data[i], TIME_INFINITE) != MSG_OK) {
      break;
    }
  }
  return i;
}

static size_t console_read(void *instance, uint8_t *data, size_t n) {
  (void)instance;
  return streamRead(console_device, data, n);
}

static msg_t console_put(void *instance, uint8_t c) {
  (void)instance;
  return chMBPostTimeout(&console_queue, c, TIME_INFINITE);
}

static msg_t console_get(void *instance) {
  (void)instance;
  return streamGet(console_device);
}

static const struct BaseSequentialStreamVMT console_vmt = {
  0U, console_write, console_read, console_put, console_get
};
static BaseSequentialStream console_stream = { &console_vmt };

static THD_FUNCTION(console_thread, arg) {
  msg_t item;
  uint8_t buffer[64];

  (void)arg;
  chRegSetThreadName("console");
  while (true) {
    size_t n = 0U, sent = 0U;
    bool flush = false;

    if (chMBFetchTimeout(&console_queue, &item, TIME_INFINITE) != MSG_OK) {
      continue;
    }
    do {
      if (item == CONSOLE_FLUSH_MARK) {
        flush = true;
        break;
      }
      buffer[n++] = (uint8_t)item;
    } while (n < sizeof(buffer) &&
             chMBFetchTimeout(&console_queue, &item, TIME_IMMEDIATE) == MSG_OK);
    while (sent < n) {
      size_t count = streamWrite(console_device, buffer + sent, n - sent);
      if (count == 0U) {
        chMtxLock(&log_mutex);
        console_failed += (uint32_t)(n - sent);
        chMtxUnlock(&log_mutex);
        break;
      }
      sent += count;
    }
    if (flush) {
      console_flush_ok = console_flush_device == NULL || console_flush_device();
      chSemSignal(&console_flushed);
    }
  }
}

static THD_FUNCTION(forward_thread, arg) {
  struct netconn *conn = NULL;

  (void)arg;
  chRegSetThreadName("syslog");
  while (true) {
    log_record_t record;
    ip4_addr_t server;
    ip_addr_t address;
    struct netbuf *buf;
    char packet[LOG_RECORD_SIZE + 48U];
    int length;
    err_t err = ERR_MEM;

    chSemWait(&forward_available);
    chMtxLock(&log_mutex);
    record = pending[pending_head];
    pending_head = (pending_head + 1U) % LOG_QUEUE_SIZE;
    pending_count--;
    server = log_server;
    chMtxUnlock(&log_mutex);
    IP_ADDR4(&address, ip4_addr1(&server), ip4_addr2(&server),
             ip4_addr3(&server), ip4_addr4(&server));
    length = chsnprintf(packet, sizeof(packet), "<%u>1 - chibios chibios - - - %s",
                        8U + record.severity, record.text);
    if (conn == NULL) {
      conn = netconn_new(NETCONN_UDP);
    }
    buf = conn != NULL ? netbuf_new() : NULL;
    if (buf != NULL) {
      err = netbuf_ref(buf, packet, (u16_t)length);
      if (err == ERR_OK) {
        err = netconn_sendto(conn, buf, &address, SYSLOG_PORT);
      }
      netbuf_delete(buf);
    }
    if (err != ERR_OK) {
      chMtxLock(&log_mutex);
      forward_failed++;
      chMtxUnlock(&log_mutex);
    }
  }
}

void cli_syslog_init(BaseSequentialStream *device, bool (*flush)(void)) {
  console_device = device;
  console_flush_device = flush;
  chMtxObjectInit(&log_mutex);
  chMtxObjectInit(&console_flush_mutex);
  chSemObjectInit(&console_flushed, 0);
  chSemObjectInit(&forward_available, 0);
  chMBObjectInit(&console_queue, console_queue_storage, CONSOLE_QUEUE_SIZE);
  chThdCreateStatic(console_wa, sizeof(console_wa), NORMALPRIO,
                    console_thread, NULL);
  chThdCreateStatic(forward_wa, sizeof(forward_wa), NORMALPRIO,
                    forward_thread, NULL);
}

BaseSequentialStream *cli_syslog_console(void) {
  return &console_stream;
}

bool cli_syslog_flush(void) {
  bool ok = false;
  chMtxLock(&console_flush_mutex);
  if (chMBPostTimeout(&console_queue, CONSOLE_FLUSH_MARK, TIME_INFINITE) == MSG_OK) {
    chSemWait(&console_flushed);
    ok = console_flush_ok;
  }
  chMtxUnlock(&console_flush_mutex);
  return ok;
}

void cli_syslog_set_server(const ip4_addr_t *server) {
  chMtxLock(&log_mutex);
  log_server = *server;
  chMtxUnlock(&log_mutex);
}

void cli_syslog_network_ready(void) {
  chMtxLock(&log_mutex);
  network_ready = true;
  chMtxUnlock(&log_mutex);
}

void cli_syslog_vprintf(unsigned severity, const char *fmt, va_list ap) {
  log_record_t record;
  uint32_t ms = (uint32_t)(((uint64_t)chVTGetSystemTimeX() * 1000U) /
                           CH_CFG_ST_FREQUENCY);
  int prefix, length;
  bool queued = false;

  record.severity = severity <= 7U ? severity : 7U;
  prefix = chsnprintf(record.text, sizeof(record.text), "[%lu.%03lu] ",
                      (unsigned long)(ms / 1000U), (unsigned long)(ms % 1000U));
  length = chvsnprintf(record.text + prefix, sizeof(record.text) - (size_t)prefix,
                       fmt, ap);
  if (length < 0 || (size_t)length >= sizeof(record.text) - (size_t)prefix) {
    static const char suffix[] = " [truncated]";
    memcpy(record.text + sizeof(record.text) - sizeof(suffix), suffix,
           sizeof(suffix));
  }
  chMtxLock(&log_mutex);
  record.sequence = ++log_sequence;
  if (length < 0 || (size_t)length >= sizeof(record.text) - (size_t)prefix) {
    truncated++;
  }
  if (history_count == LOG_HISTORY_SIZE) {
    history_overwritten++;
  }
  else {
    history_count++;
  }
  history[history_head] = record;
  history_head = (history_head + 1U) % LOG_HISTORY_SIZE;
  if (network_ready && !ip4_addr_isany(&log_server)) {
    if (pending_count == LOG_QUEUE_SIZE) {
      forward_dropped++;
    }
    else {
      pending[(pending_head + pending_count) % LOG_QUEUE_SIZE] = record;
      pending_count++;
      queued = true;
    }
  }
  else {
    forward_skipped++;
  }
  chMtxUnlock(&log_mutex);
  if (queued) {
    chSemSignal(&forward_available);
  }
  chprintf(&console_stream, "%s\r\n", record.text);
}

void cli_syslog_printf(unsigned severity, const char *fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  cli_syslog_vprintf(severity, fmt, ap);
  va_end(ap);
}

void cli_syslog_cmd(BaseSequentialStream *chp, int argc, char *argv[]) {
  if (argc == 1 && strcmp(argv[0], "show") == 0) {
    unsigned count, start, i;
    uint32_t first_sequence;
    chMtxLock(&log_mutex);
    count = history_count;
    start = (history_head + LOG_HISTORY_SIZE - count) % LOG_HISTORY_SIZE;
    first_sequence = log_sequence - count + 1U;
    chMtxUnlock(&log_mutex);
    for (i = 0U; i < count; i++) {
      log_record_t record;
      chMtxLock(&log_mutex);
      record = history[(start + i) % LOG_HISTORY_SIZE];
      chMtxUnlock(&log_mutex);
      if (record.sequence != first_sequence + i) {
        chprintf(chp, "syslog: history changed during display\r\n");
        break;
      }
      chprintf(chp, "%s\r\n", record.text);
    }
  }
  else if (argc == 0 || (argc == 1 && strcmp(argv[0], "status") == 0)) {
    ip4_addr_t server;
    uint32_t overwritten, dropped, failed, skipped, cuts, serial_errors;
    bool ready;
    char text[IP4ADDR_STRLEN_MAX];
    chMtxLock(&log_mutex);
    server = log_server;
    ready = network_ready;
    overwritten = history_overwritten;
    dropped = forward_dropped;
    failed = forward_failed;
    skipped = forward_skipped;
    cuts = truncated;
    serial_errors = console_failed;
    chMtxUnlock(&log_mutex);
    chprintf(chp, "syslog: %s:514, network %s\r\n",
             ip4addr_ntoa_r(&server, text, sizeof(text)), ready ? "ready" : "not ready");
    chprintf(chp, "history overwritten=%lu, UDP skipped=%lu dropped=%lu failed=%lu, "
             "truncated=%lu, console bytes lost=%lu\r\n",
             (unsigned long)overwritten, (unsigned long)skipped,
             (unsigned long)dropped, (unsigned long)failed, (unsigned long)cuts,
             (unsigned long)serial_errors);
  }
  else if (argc == 2 && strcmp(argv[0], "test") == 0) {
    cli_syslog_printf(6U, "%s", argv[1]);
  }
  else {
    chprintf(chp, "usage: syslog status|show|test <message>\r\n");
  }
}

CLI_XSHELL_ADAPTER(cli_syslog_cmd)
