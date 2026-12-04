/*
    ChibiOS - Copyright (C) 2026 Xael South.

    Licensed under the Apache License, Version 2.0 (the "License");
    you may not use this file except in compliance with the License.
    You may obtain a copy of the License at

        http://www.apache.org/licenses/LICENSE-2.0
*/

#include "ch.h"
#include "hal.h"
#include "chprintf.h"
#include "usb_rndis.h"
#include "gdb_arm.h"
#include "gdb_session.h"

#include <string.h>

#define INSPECT_EP 3U
#define PACKET_SIZE 1024U
#define MAX_THREADS 32U
#define THREAD_NAME_SIZE 32U

extern void gdb_usb_inspect_trap(void);

static uint8_t initial[2U * PACKET_SIZE + 4U];
static size_t initial_size;
static uint8_t packet[PACKET_SIZE], previous[PACKET_SIZE], reply[PACKET_SIZE];
static uint8_t frame[2U * PACKET_SIZE + 4U], scratch[PACKET_SIZE];
static uint8_t rx[512U], tx[2U * PACKET_SIZE + 4U];
static gdb_session_t session;
static gdb_target_t target;
static bool session_ok;

#if defined(GDB_USB_EXECUTE)
#define MAX_BREAKPOINTS 16U
extern const uint8_t __text_base__[], __text_end__[];
static gdb_arm_breakpoint_t breakpoint_slots[MAX_BREAKPOINTS];
static gdb_arm_breakpoints_t breakpoints;
static gdb_arm_context_t *stopped_context;
static volatile bool session_active;
static bool session_initialized;
static bool manual_snapshot_ready;
static uint32_t attached_epoch;
#endif

typedef struct {
  uint32_t id;
  char name[THREAD_NAME_SIZE];
  uint8_t state;
  uint8_t registers[GDB_ARM_REGISTER_BYTES];
  uint8_t valid[GDB_ARM_REGISTER_BYTES];
} thread_snapshot_t;

static thread_snapshot_t threads[MAX_THREADS];
static size_t thread_count, selected_thread, current_thread_index;
static const char *const thread_state_names[] = {CH_STATE_NAMES};

static void snapshot_register(thread_snapshot_t *thread, unsigned reg,
                              uint32_t value) {
  size_t offset = reg * 4U;
  thread->registers[offset] = (uint8_t)value;
  thread->registers[offset + 1U] = (uint8_t)(value >> 8);
  thread->registers[offset + 2U] = (uint8_t)(value >> 16);
  thread->registers[offset + 3U] = (uint8_t)(value >> 24);
  memset(thread->valid + offset, 1, 4U);
}

/* Call only with the registry stable and interrupts masked. */
static bool snapshot_threads(void) {
  const uintptr_t ram_start = 0x40000000U;
  const uintptr_t ram_end = ram_start + IMX23_RAM_SIZE;
  ch_queue_t *head = REG_HEADER(currcore);
  thread_t *current = __instance_get_currthread(currcore);
  ch_queue_t *q;
  bool found_current = false;

  thread_count = 0U;
  for (q = head->next; q != head; q = q->next) {
    thread_t *tp;
    thread_snapshot_t *snap;
    uintptr_t low, high, sp;
    const struct port_intctx *ctx;
    size_t i;

    if (q == NULL || thread_count == MAX_THREADS) return false;
    tp = __CH_OWNEROF(q, thread_t, rqueue);
    snap = &threads[thread_count];
    memset(snap, 0, sizeof(*snap));
    snap->id = (uint32_t)(uintptr_t)tp;
    if (snap->id == 0U || tp->state >=
        sizeof(thread_state_names) / sizeof(thread_state_names[0])) return false;
    snap->state = tp->state;
    if (tp->name != NULL) {
      for (i = 0U; i + 1U < sizeof(snap->name) && tp->name[i] != '\0'; i++)
        snap->name[i] = tp->name[i];
    }
    if (tp == current) {
      current_thread_index = thread_count;
      found_current = true;
    }
    else {
      low = (uintptr_t)tp->wabase;
      high = (uintptr_t)tp->waend;
      sp = (uintptr_t)tp->ctx.sp;
      if (low >= ram_start && high <= ram_end && low <= high &&
          sp >= low && sp <= high && (sp & 3U) == 0U &&
          sizeof(*ctx) <= high - sp) {
        ctx = tp->ctx.sp;
        snapshot_register(snap, 4U, (uint32_t)(uintptr_t)ctx->r4);
        snapshot_register(snap, 5U, (uint32_t)(uintptr_t)ctx->r5);
        snapshot_register(snap, 6U, (uint32_t)(uintptr_t)ctx->r6);
        snapshot_register(snap, 7U, (uint32_t)(uintptr_t)ctx->r7);
        snapshot_register(snap, 8U, (uint32_t)(uintptr_t)ctx->r8);
        snapshot_register(snap, 9U, (uint32_t)(uintptr_t)ctx->r9);
        snapshot_register(snap, 10U, (uint32_t)(uintptr_t)ctx->r10);
        snapshot_register(snap, 11U, (uint32_t)(uintptr_t)ctx->r11);
        snapshot_register(snap, 13U, (uint32_t)(sp + sizeof(*ctx)));
        snapshot_register(snap, 15U, (uint32_t)(uintptr_t)ctx->lr);
      }
    }
    thread_count++;
  }
  selected_thread = current_thread_index;
  return found_current;
}

static gdb_thread_result_t thread_at(void *arg, size_t index, uint64_t *id) {
  (void)arg;
  if (index >= thread_count) return GDB_THREAD_END;
  *id = threads[index].id;
  return GDB_THREAD_ITEM;
}

static bool current_thread(void *arg, uint64_t *id) {
  (void)arg;
  if (current_thread_index >= thread_count) return false;
  *id = threads[current_thread_index].id;
  return true;
}

static bool select_thread(void *arg, bool for_continue, uint64_t id) {
  size_t i;
  (void)arg;
  if (for_continue)
    return id == 0U || id == UINT64_MAX ||
           id == threads[current_thread_index].id;
  if (id == 0U) {
    selected_thread = current_thread_index;
    return true;
  }
  for (i = 0U; i < thread_count; i++) {
    if (threads[i].id == id) {
      selected_thread = i;
      return true;
    }
  }
  return false;
}

static bool thread_info(void *arg, uint64_t id, uint8_t *data,
                        size_t capacity, size_t *size) {
  size_t i;
  (void)arg;
  for (i = 0U; i < thread_count; i++) {
    if (threads[i].id == id) {
      const char *name = threads[i].name[0] != '\0' ?
                         threads[i].name : "unnamed";
      const char *state = thread_state_names[threads[i].state];
      size_t name_size = strlen(name), state_size = strlen(state);
      *size = name_size + 1U + state_size;
      if (*size > capacity) return false;
      memcpy(data, name, name_size);
      data[name_size] = ' ';
      memcpy(data + name_size + 1U, state, state_size);
      return true;
    }
  }
  return false;
}

static bool read_registers_partial(void *arg, uint8_t *data, uint8_t *valid,
                                   size_t capacity, size_t *size) {
  (void)arg;
  if (selected_thread >= thread_count || capacity < GDB_ARM_REGISTER_BYTES)
    return false;
  memcpy(data, threads[selected_thread].registers, GDB_ARM_REGISTER_BYTES);
  memcpy(valid, threads[selected_thread].valid, GDB_ARM_REGISTER_BYTES);
  *size = GDB_ARM_REGISTER_BYTES;
  return true;
}

static bool read_memory(void *arg, uint64_t address, uint8_t *data, size_t size) {
  const uint64_t base = 0x40000000U;
  const uint64_t end = base + IMX23_RAM_SIZE;
  (void)arg;
  if (address < base || address > end || size > end - address) return false;
  memcpy(data, (const void *)(uintptr_t)address, size);
#if defined(GDB_USB_EXECUTE)
  return gdb_arm_breakpoint_overlay(&breakpoints, address, data, size);
#else
  return true;
#endif
}

#if defined(GDB_USB_EXECUTE)
static bool read_code(void *arg, uint64_t address, uint8_t *data, size_t size) {
  const uint64_t base = 0x40000000U;
  const uint64_t end = base + IMX23_RAM_SIZE;
  (void)arg;
  if (address < base || address > end || size > end - address) return false;
  memcpy(data, (const void *)(uintptr_t)address, size);
  return true;
}

static bool write_code(void *arg, uint64_t address, const uint8_t *data,
                       size_t size) {
  uint64_t start = (uintptr_t)__text_base__;
  uint64_t end = (uintptr_t)__text_end__;
  uint32_t value;
  (void)arg;
  if ((size != 2U && size != 4U) || address < start || address > end ||
      size > end - address || (address & (size - 1U)) != 0U) return false;
  value = (uint32_t)data[0] | ((uint32_t)data[1] << 8);
  if (size == 4U) {
    value |= ((uint32_t)data[2] << 16) | ((uint32_t)data[3] << 24);
    *(volatile uint32_t *)(uintptr_t)address = value;
  }
  else {
    *(volatile uint16_t *)(uintptr_t)address = (uint16_t)value;
  }
  __asm__ volatile ("mcr p15, 0, %0, c7, c10, 4\n\t"
                    "mcr p15, 0, %0, c7, c5, 0\n\t"
                    "b 1f\n\t"
                    "1:" : : "r" (0) : "memory");
  return true;
}

static bool breakpoint_allowed(void *arg, uint64_t address, size_t size) {
  uint64_t start = (uintptr_t)__text_base__;
  uint64_t end = (uintptr_t)__text_end__;
  (void)arg;
  return address >= start && address <= end && size <= end - address;
}

static bool breakpoint(void *arg, bool insert, uint64_t address, size_t kind) {
  (void)arg;
  return gdb_arm_breakpoint_set(&breakpoints, insert, address, kind);
}

static bool prepare_resume(void *arg, bool step, bool has_address,
                           uint64_t address) {
  unsigned align;
  (void)arg;
  if (step || stopped_context == NULL) return false;
  align = (stopped_context->cpsr & 0x20U) != 0U ? 2U : 4U;
  if (!has_address) address = stopped_context->r[15];
  if (gdb_arm_breakpoint_present(&breakpoints, (uint32_t)address, align))
    return false;
  if (!has_address) return true;
  if (!breakpoint_allowed(NULL, address, align) ||
      (address & (align - 1U)) != 0U) return false;
  stopped_context->r[15] = (uint32_t)address;
  snapshot_register(&threads[current_thread_index], 15U, (uint32_t)address);
  return true;
}

static void snapshot_exception(const gdb_arm_context_t *context) {
  uint32_t mode = context->cpsr & 0x1fU;
  if ((mode == 0x10U || mode == 0x1fU) &&
      (context->cpsr & 0x80U) == 0U && snapshot_threads()) return;
  thread_count = 1U;
  selected_thread = current_thread_index = 0U;
  memset(&threads[0], 0, sizeof(threads[0]));
  threads[0].id = 1U;
  threads[0].state = CH_STATE_CURRENT;
  memcpy(threads[0].name, "exception", sizeof("exception"));
}

static void cleanup_fatal(void) {
  const char *message = "\r\nGDB breakpoint cleanup failed; reset required\r\n";
  while (*message != '\0') {
    unsigned timeout = 1000000U;
    while ((IMX23_PL011->FR & IMX23_PL011_FR_TXFF) != 0U && timeout != 0U)
      timeout--;
    if (timeout != 0U) IMX23_PL011->DR = (uint8_t)*message;
    message++;
  }
  for (;;) {}
}
#endif

static bool detach(void *arg) {
  (void)arg;
#if defined(GDB_USB_EXECUTE)
  return gdb_arm_breakpoint_clear(&breakpoints);
#else
  return true;
#endif
}

static const gdb_target_ops_t ops = {
  .read_memory = read_memory,
#if defined(GDB_USB_EXECUTE)
  .breakpoint = breakpoint,
  .prepare_resume = prepare_resume,
#endif
  .detach = detach,
  .thread_at = thread_at,
  .current_thread = current_thread,
  .select_thread = select_thread,
  .thread_info = thread_info,
  .read_registers_partial = read_registers_partial
};

static bool send_bytes(void *arg, const uint8_t *data, size_t size) {
  size_t sent;
  (void)arg;
  if (size == 0U || size > sizeof(tx)) return false;
  memcpy(tx, data, size);
  return imx23_usb_poll_transfer(&USBD1, INSPECT_EP, true, tx, size, &sent) &&
         sent == size;
}

#if !defined(GDB_USB_EXECUTE)
bool gdb_arm_undefined_handler(gdb_arm_context_t *context) {
  gdb_session_event_t event = GDB_SESSION_NONE;
  size_t i, n;

  if (context->r[15] != (uintptr_t)gdb_usb_inspect_trap) return false;
  if (!gdb_arm_encode_registers(context, threads[current_thread_index].registers,
                                GDB_ARM_REGISTER_BYTES)) return false;
  memset(threads[current_thread_index].valid, 1, GDB_ARM_REGISTER_BYTES);
  target.ops = &ops;
  target.arg = NULL;
  target.scratch = scratch;
  target.scratch_size = sizeof(scratch);
  target.stop_signal = 5U;
  target.target_xml = gdb_arm_target_xml;
  session_ok = gdb_session_init(&session, &target, send_bytes, NULL,
                                packet, sizeof(packet), previous,
                                sizeof(previous), reply, sizeof(reply),
                                frame, sizeof(frame));
  if (session_ok) {
    for (i = 0U; i < initial_size && event == GDB_SESSION_NONE; i++)
      event = gdb_session_feed(&session, initial[i]);
    while (event == GDB_SESSION_NONE) {
      if (!imx23_usb_poll_transfer(&USBD1, INSPECT_EP, false, rx, sizeof(rx),
                                   &n)) {
        event = GDB_SESSION_ERROR;
        break;
      }
      for (i = 0U; i < n && event == GDB_SESSION_NONE; i++)
        event = gdb_session_feed(&session, rx[i]);
    }
    session_ok = event == GDB_SESSION_DETACH;
    if (!gdb_session_close(&session)) session_ok = false;
  }
  context->r[15] += 4U;
  return true;
}
#else
static void finish_session(void) {
  if (session_initialized) {
    if (session.running && !gdb_session_record_stop(&session, 2U))
      cleanup_fatal();
    if (!gdb_session_close(&session)) cleanup_fatal();
  }
  session_active = false;
}

bool gdb_arm_undefined_handler(gdb_arm_context_t *context) {
  gdb_session_event_t event = GDB_SESSION_NONE;
  bool manual = context->r[15] == (uintptr_t)gdb_usb_inspect_trap;
  bool initial_stop = !session_initialized;
  size_t i, n;

  if (!session_active) return false;
  if (!manual) {
    size_t kind = (context->cpsr & 0x20U) != 0U ? 2U : 4U;
    if (!session_initialized || !session.running ||
        !gdb_arm_breakpoint_present(&breakpoints, context->r[15], kind) ||
        !gdb_arm_breakpoint_set(&breakpoints, true, context->r[15], kind))
      return false;
  }
  else {
    if (session_initialized && !session.running) return false;
    context->r[15] += 4U;
  }
  if (!initial_stop && !(manual && manual_snapshot_ready))
    snapshot_exception(context);
  manual_snapshot_ready = false;
  stopped_context = context;
  if (!gdb_arm_encode_registers(context, threads[current_thread_index].registers,
                                GDB_ARM_REGISTER_BYTES)) cleanup_fatal();
  memset(threads[current_thread_index].valid, 1, GDB_ARM_REGISTER_BYTES);
  if (initial_stop) {
    target.ops = &ops;
    target.arg = NULL;
    target.scratch = scratch;
    target.scratch_size = sizeof(scratch);
    target.stop_signal = 5U;
    target.target_xml = gdb_arm_target_xml;
    session_initialized = gdb_session_init(&session, &target, send_bytes, NULL,
                                           packet, sizeof(packet), previous,
                                           sizeof(previous), reply, sizeof(reply),
                                           frame, sizeof(frame));
    if (!session_initialized) event = GDB_SESSION_ERROR;
  }
  else if (!gdb_session_report_stop(&session, manual ? 2U : 5U)) {
    event = GDB_SESSION_ERROR;
  }
  if (event == GDB_SESSION_NONE) {
    for (i = 0U; i < initial_size && event == GDB_SESSION_NONE; i++)
      event = gdb_session_feed(&session, initial[i]);
    if (event == GDB_SESSION_RESUME && i < initial_size) {
      memmove(initial, initial + i, initial_size - i);
      initial_size -= i;
    }
    else {
      initial_size = 0U;
    }
    while (event == GDB_SESSION_NONE) {
      if (!imx23_usb_poll_receive_wait(&USBD1, INSPECT_EP, rx, sizeof(rx), &n)) {
        event = GDB_SESSION_ERROR;
        break;
      }
      for (i = 0U; i < n && event == GDB_SESSION_NONE; i++)
        event = gdb_session_feed(&session, rx[i]);
      if (event == GDB_SESSION_RESUME && i < n) {
        initial_size = n - i;
        memcpy(initial, rx + i, initial_size);
      }
    }
  }
  stopped_context = NULL;
  if (event == GDB_SESSION_RESUME) {
    if (imx23_usb_poll_receive_start(&USBD1, INSPECT_EP, rx, sizeof(rx)))
      return true;
    event = GDB_SESSION_ERROR;
  }
  session_ok = event == GDB_SESSION_DETACH;
  finish_session();
  return true;
}
#endif

#if defined(GDB_USB_EXECUTE)
static void monitor_session(uint32_t bus_epoch, bool *intact) {
  while (session_active) {
    const uint8_t *input = NULL;
    size_t i, n = 0U;
    bool received = false, interrupted = false;
    gdb_session_event_t event = GDB_SESSION_NONE;

    chSysLock();
    if (bus_epoch != usb_rndis_serial_bus_epoch() || USBD1.state != USB_ACTIVE) {
      *intact = false;
      session_ok = false;
      finish_session();
    }
    else if (attached_epoch != usb_rndis_serial_epoch()) {
      session_ok = false;
      finish_session();
    }
    else if (initial_size != 0U) {
      input = initial;
      n = initial_size;
      initial_size = 0U;
    }
    else {
      imx23_usb_poll_rx_status_t status =
        imx23_usb_poll_receive_result(&USBD1, INSPECT_EP, &n);
      if (status == IMX23_USB_POLL_RX_READY) {
        input = rx;
        received = true;
      }
      else if (status != IMX23_USB_POLL_RX_PENDING) {
        session_ok = false;
        finish_session();
      }
    }
    for (i = 0U; session_active && i < n; i++) {
      event = gdb_session_feed(&session, input[i]);
      if (event == GDB_SESSION_INTERRUPT) {
        initial_size = n - i - 1U;
        memmove(initial, input + i + 1U, initial_size);
        manual_snapshot_ready = snapshot_threads();
        gdb_usb_inspect_trap();
        interrupted = true;
        break;
      }
      if (event != GDB_SESSION_NONE) {
        session_ok = false;
        finish_session();
        break;
      }
    }
    if (session_active && received && !interrupted &&
        !imx23_usb_poll_receive_start(&USBD1, INSPECT_EP, rx, sizeof(rx))) {
      session_ok = false;
      finish_session();
    }
    chSysUnlock();
    if (session_active) chThdSleepMilliseconds(5U);
  }
}
#endif

void gdb_usb_inspect_command(BaseSequentialStream *chp, int argc, char *argv[]) {
  gdb_rsp_decoder_t decoder;
  gdb_rsp_event_t event = GDB_RSP_NONE;
  uint8_t decoded[PACKET_SIZE];
  const char *error = NULL;
  bool acquired = false, claimed = false, intact = true, snapshot_ok = false;
  uint32_t bus_epoch = 0U;
  systime_t start;

  (void)argv;
  if (argc != 0) {
    chprintf(chp, "usage: gdbinspect\r\n");
    return;
  }
  if (USBD1.state != USB_ACTIVE) {
    chprintf(chp, "wait for USB configuration first; check usbnet status\r\n");
    return;
  }
#if defined(GDB_USB_EXECUTE)
  chprintf(chp, "Waiting for GDB on USB serial; experimental execution\r\n");
#else
  chprintf(chp, "Waiting for GDB on USB serial; inspection only\r\n");
#endif
  gdb_rsp_decoder_init(&decoder, decoded, sizeof(decoded));
  initial_size = 0U;
  chSysLock();
  acquired = usb_rndis_serial_acquireI();
  if (acquired) claimed = imx23_usb_poll_claim(&USBD1, INSPECT_EP);
  bus_epoch = usb_rndis_serial_bus_epoch();
  if (acquired) chSchRescheduleS();
  chSysUnlock();
  if (!acquired) error = "USB serial is unavailable or already owned";
  else if (!claimed) error = "USB endpoint claim failed";

  start = chVTGetSystemTimeX();
  while (error == NULL && event != GDB_RSP_PACKET &&
         chVTTimeElapsedSinceX(start) < TIME_MS2I(30000)) {
    imx23_usb_poll_rx_status_t status;
    size_t n = 0U, i;

    chSysLock();
    if (bus_epoch != usb_rndis_serial_bus_epoch() || USBD1.state != USB_ACTIVE) {
      intact = false;
      error = "USB bus changed; reconnect or reset";
      status = IMX23_USB_POLL_RX_ERROR;
    }
    else {
      status = imx23_usb_poll_receive_result(&USBD1, INSPECT_EP, &n);
      if (status == IMX23_USB_POLL_RX_IDLE &&
          !imx23_usb_poll_receive_start(&USBD1, INSPECT_EP, rx, sizeof(rx)))
        error = "USB receive start failed";
    }
    chSysUnlock();
    if (status == IMX23_USB_POLL_RX_ERROR && error == NULL)
      error = "USB receive failed";
    if (status == IMX23_USB_POLL_RX_READY) {
      for (i = 0U; i < n; i++) {
        if (initial_size == 0U && rx[i] != '$') continue;
        if (initial_size == sizeof(initial)) {
          error = "GDB initial packet too large";
          break;
        }
        initial[initial_size++] = rx[i];
        if (event == GDB_RSP_PACKET) continue;
        event = gdb_rsp_decode(&decoder, rx[i]);
        if (event == GDB_RSP_INVALID || event == GDB_RSP_OVERFLOW) {
          error = "Invalid GDB initial packet";
          break;
        }
      }
    }
    if (error == NULL && event != GDB_RSP_PACKET)
      chThdSleepMilliseconds(5U);
  }
  if (error == NULL && event != GDB_RSP_PACKET)
    error = "GDB receive timed out";

  chSysLock();
  if (bus_epoch != usb_rndis_serial_bus_epoch() || USBD1.state != USB_ACTIVE) {
    intact = false;
    error = "USB bus changed; reconnect or reset";
  }
  if (error == NULL) {
    snapshot_ok = snapshot_threads();
    if (snapshot_ok) {
#if defined(GDB_USB_EXECUTE)
      memset(breakpoint_slots, 0, sizeof(breakpoint_slots));
      breakpoints = (gdb_arm_breakpoints_t){
        .slots = breakpoint_slots, .count = MAX_BREAKPOINTS,
        .read = read_code, .write = write_code, .allowed = breakpoint_allowed
      };
      session_initialized = false;
      session_active = true;
      manual_snapshot_ready = false;
      attached_epoch = usb_rndis_serial_epoch();
#endif
      gdb_usb_inspect_trap();
#if defined(GDB_USB_EXECUTE)
      if (session_active) {
        chSysUnlock();
        monitor_session(bus_epoch, &intact);
        chSysLock();
      }
#endif
    }
    else error = "Thread snapshot failed or exceeds the thread limit";
  }
  if (claimed && !imx23_usb_poll_release(&USBD1, INSPECT_EP)) intact = false;
  if (acquired && !usb_rndis_serial_releaseI(claimed, intact))
    error = "USB serial release failed";
  if (acquired) chSchRescheduleS();
  chSysUnlock();
  if (error != NULL) chprintf(chp, "%s\r\n", error);
  else if (!intact) chprintf(chp, "USB bus changed; reconnect or reset\r\n");
  else if (!session_ok) chprintf(chp, "GDB session interrupted\r\n");
  else chprintf(chp, "GDB detached\r\n");
}
