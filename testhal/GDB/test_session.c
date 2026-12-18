#include <assert.h>
#include <string.h>

#include "gdb_session.h"

typedef struct {
  uint8_t output[1024];
  size_t length;
  unsigned writes;
  unsigned detaches;
  bool fail;
  bool detach_fail;
} fake_t;

static bool send_data(void *arg, const uint8_t *data, size_t n) {
  fake_t *f = arg;
  if (f->fail || n > sizeof(f->output) - f->length) return false;
  memcpy(f->output + f->length, data, n);
  f->length += n;
  return true;
}

static bool write_memory(void *arg, uint64_t addr, const uint8_t *data, size_t n) {
  fake_t *f = arg;
  if (addr != 2U || n != 1U || data[0] != 0xabU) return false;
  f->writes++;
  return true;
}

static bool resume(void *arg, bool step, bool has_addr, uint64_t addr) {
  (void)arg; (void)step; (void)has_addr; (void)addr;
  return true;
}

static bool detach(void *arg) {
  fake_t *f = arg;
  f->detaches++;
  return !f->detach_fail;
}

static gdb_session_event_t packet(gdb_session_t *s, const char *text) {
  uint8_t frame[128];
  size_t n, i;
  gdb_session_event_t event = GDB_SESSION_NONE;
  assert(gdb_rsp_encode((const uint8_t *)text, strlen(text), frame,
                        sizeof(frame), &n));
  for (i = 0U; i < n; i++) event = gdb_session_feed(s, frame[i]);
  return event;
}

int main(void) {
  static const gdb_target_ops_t ops = {
    .write_memory = write_memory,
    .prepare_resume = resume,
    .detach = detach
  };
  uint8_t input[64], previous[64], scratch[8], reply[64], frame[132];
  fake_t fake = {0};
  gdb_target_t target = {.ops = &ops, .arg = &fake, .scratch = scratch,
                         .scratch_size = sizeof(scratch), .stop_signal = 5U};
  gdb_session_t session;

  assert(!gdb_session_init(&session, &target, send_data, &fake, input, sizeof(input),
                           previous, sizeof(previous), reply, sizeof(reply),
                           frame, sizeof(frame) - 1U));
  assert(gdb_session_init(&session, &target, send_data, &fake, input, sizeof(input),
                          previous, sizeof(previous), reply, sizeof(reply),
                          frame, sizeof(frame)));
  assert(packet(&session, "M2,1:ab") == GDB_SESSION_NONE);
  assert(fake.writes == 1U && fake.length == 7U);
  assert(memcmp(fake.output, "+$OK#9a", 7U) == 0);
  assert(gdb_session_feed(&session, '-') == GDB_SESSION_NONE);
  assert(fake.length == 13U && memcmp(fake.output + 7U, "$OK#9a", 6U) == 0);
  assert(packet(&session, "M2,1:ab") == GDB_SESSION_NONE);
  assert(fake.writes == 1U && fake.length == 20U);
  assert(gdb_session_feed(&session, '+') == GDB_SESSION_NONE);
  assert(packet(&session, "c") == GDB_SESSION_RESUME);
  assert(gdb_session_feed(&session, 3U) == GDB_SESSION_INTERRUPT);
  assert(gdb_session_report_stop(&session, 5U));
  assert(gdb_session_feed(&session, '+') == GDB_SESSION_NONE);
  assert(packet(&session, "D") == GDB_SESSION_NONE);
  assert(fake.detaches == 1U);
  assert(gdb_session_feed(&session, '+') == GDB_SESSION_DETACH);
  assert(gdb_session_close(&session) && fake.detaches == 1U);
  assert(gdb_session_feed(&session, '+') == GDB_SESSION_ERROR);

  assert(gdb_session_init(&session, &target, send_data, &fake, input, sizeof(input),
                          previous, sizeof(previous), reply, sizeof(reply),
                          frame, sizeof(frame)));
  assert(packet(&session, "D") == GDB_SESSION_NONE);
  assert(gdb_session_close(&session) && fake.detaches == 2U);

  assert(gdb_session_init(&session, &target, send_data, &fake, input, sizeof(input),
                          previous, sizeof(previous), reply, sizeof(reply),
                          frame, sizeof(frame)));
  assert(packet(&session, "c") == GDB_SESSION_RESUME);
  assert(!gdb_session_close(&session) && fake.detaches == 2U);
  fake.fail = true;
  assert(!gdb_session_report_stop(&session, 2U));
  assert(!session.running && target.stop_signal == 2U);
  fake.detach_fail = true;
  assert(!gdb_session_close(&session) && fake.detaches == 3U);
  fake.detach_fail = false;
  assert(gdb_session_close(&session) && fake.detaches == 4U);
  assert(gdb_session_close(&session) && fake.detaches == 4U);

  assert(gdb_session_init(&session, &target, send_data, &fake, input, sizeof(input),
                          previous, sizeof(previous), reply, sizeof(reply),
                          frame, sizeof(frame)));
  fake.fail = false;
  assert(packet(&session, "c") == GDB_SESSION_RESUME);
  fake.fail = true;
  assert(gdb_session_record_stop(&session, 2U));
  assert(!gdb_session_record_stop(&session, 2U));
  assert(gdb_session_close(&session) && fake.detaches == 5U);

  assert(gdb_session_init(&session, &target, send_data, &fake, input, sizeof(input),
                          previous, sizeof(previous), reply, sizeof(reply),
                          frame, sizeof(frame)));
  fake.fail = true;
  assert(packet(&session, "?") == GDB_SESSION_ERROR);
  assert(gdb_session_close(&session) && fake.detaches == 6U);
  return 0;
}
