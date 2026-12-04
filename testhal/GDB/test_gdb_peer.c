#include <arpa/inet.h>
#include <assert.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

#include "gdb_rsp.h"
#include "gdb_session.h"
#include "gdb_target.h"
#include "gdb_arm.h"

typedef struct {
  gdb_arm_context_t regs;
  uint8_t memory[128];
  bool detached;
  unsigned resumed;
  uint64_t selected;
  bool selected_second;
  gdb_arm_breakpoint_t slots[8];
  gdb_arm_breakpoints_t breakpoints;
} fake_t;

static bool read_regs(void *arg, uint8_t *data, size_t cap, size_t *n) {
  fake_t *f = arg;
  if (!gdb_arm_encode_registers(&f->regs, data, cap)) return false;
  *n = GDB_ARM_REGISTER_BYTES;
  return true;
}

static bool write_regs(void *arg, const uint8_t *data, size_t n) {
  fake_t *f = arg;
  return gdb_arm_decode_registers(&f->regs, data, n);
}

static bool read_regs_partial(void *arg, uint8_t *data, uint8_t *valid,
                              size_t cap, size_t *n) {
  fake_t *f = arg;
  gdb_arm_context_t saved = f->regs;
  if (f->selected == 2U) saved.r[15] = 0x40U;
  if (!gdb_arm_encode_registers(&saved, data, cap)) return false;
  memset(valid, 1, GDB_ARM_REGISTER_BYTES);
  if (f->selected == 2U) memset(valid, 0, 4U * 4U);
  *n = GDB_ARM_REGISTER_BYTES;
  return true;
}

static gdb_thread_result_t thread_at(void *arg, size_t index, uint64_t *id) {
  (void)arg;
  if (index >= 2U) return GDB_THREAD_END;
  *id = index + 1U;
  return GDB_THREAD_ITEM;
}

static bool current_thread(void *arg, uint64_t *id) {
  (void)arg;
  *id = 1U;
  return true;
}

static bool select_thread(void *arg, bool for_continue, uint64_t id) {
  fake_t *f = arg;
  if (for_continue) return id == 0U || id == UINT64_MAX || id == 1U;
  if (id > 2U) return false;
  f->selected = id == 0U ? 1U : id;
  if (f->selected == 2U) f->selected_second = true;
  return true;
}

static bool thread_info(void *arg, uint64_t id, uint8_t *data, size_t cap,
                        size_t *n) {
  const char *name = id == 1U ? "running" : "sleeping";
  (void)arg;
  if ((id != 1U && id != 2U) || cap < strlen(name)) return false;
  *n = strlen(name);
  memcpy(data, name, *n);
  return true;
}

static bool read_code(void *arg, uint64_t addr, uint8_t *data, size_t n) {
  fake_t *f = arg;
  if (addr > sizeof(f->memory) || n > sizeof(f->memory) - (size_t)addr)
    return false;
  memcpy(data, f->memory + (size_t)addr, n);
  return true;
}

static bool read_memory(void *arg, uint64_t addr, uint8_t *data, size_t n) {
  fake_t *f = arg;
  return read_code(arg, addr, data, n) &&
         gdb_arm_breakpoint_overlay(&f->breakpoints, addr, data, n);
}

static bool write_memory(void *arg, uint64_t addr, const uint8_t *data, size_t n) {
  fake_t *f = arg;
  if (addr > sizeof(f->memory) || n > sizeof(f->memory) - (size_t)addr)
    return false;
  memcpy(f->memory + (size_t)addr, data, n);
  return true;
}

static bool detach(void *arg) {
  fake_t *f = arg;
  if (!gdb_arm_breakpoint_clear(&f->breakpoints)) return false;
  f->detached = true;
  return true;
}

static bool breakpoint(void *arg, bool insert, uint64_t addr, size_t kind) {
  fake_t *f = arg;
  return gdb_arm_breakpoint_set(&f->breakpoints, insert, addr, kind);
}

static bool resume(void *arg, bool step, bool has_addr, uint64_t addr) {
  fake_t *f = arg;
  uint32_t pc = f->regs.r[15];
  if (step || has_addr || addr != 0U) return false;
  while (pc < sizeof(f->memory) &&
         !gdb_arm_breakpoint_present(&f->breakpoints, pc, 4U)) pc += 4U;
  if (pc >= sizeof(f->memory)) return false;
  f->regs.r[15] = pc;
  f->resumed++;
  return true;
}

static bool send_all(void *arg, const uint8_t *data, size_t n) {
  int fd = *(int *)arg;
  while (n > 0U) {
    ssize_t sent = send(fd, data, n, MSG_NOSIGNAL);
    if (sent <= 0) return false;
    data += (size_t)sent;
    n -= (size_t)sent;
  }
  return true;
}

int main(void) {
  static const gdb_target_ops_t ops = {
    .read_registers = read_regs,
    .write_registers = write_regs,
    .read_memory = read_memory,
    .write_memory = write_memory,
    .breakpoint = breakpoint,
    .prepare_resume = resume,
    .detach = detach,
    .thread_at = thread_at,
    .current_thread = current_thread,
    .select_thread = select_thread,
    .thread_info = thread_info,
    .read_registers_partial = read_regs_partial
  };
  struct sockaddr_in address = {0};
  socklen_t address_size = sizeof(address);
  int listener, fd, status;
  pid_t child;
  char target_address[64];
  uint8_t input[1024], previous[1024], scratch[256], reply[1024], frame[2052], byte;
  gdb_session_t session;
  fake_t fake = {0};
  gdb_target_t target = {.ops = &ops, .arg = &fake, .scratch = scratch,
                         .scratch_size = sizeof(scratch),
                         .packet_size = sizeof(input), .stop_signal = 5U,
                         .target_xml = gdb_arm_target_xml};

  alarm(30);
  listener = socket(AF_INET, SOCK_STREAM, 0);
  assert(listener >= 0);
  address.sin_family = AF_INET;
  address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  assert(bind(listener, (struct sockaddr *)&address, sizeof(address)) == 0);
  assert(getsockname(listener, (struct sockaddr *)&address, &address_size) == 0);
  assert(listen(listener, 1) == 0);
  assert(snprintf(target_address, sizeof(target_address), "target remote 127.0.0.1:%u",
                  (unsigned)ntohs(address.sin_port)) > 0);
  fake.regs.cpsr = 0x1fU;
  fake.selected = 1U;
  fake.breakpoints.slots = fake.slots;
  fake.breakpoints.count = sizeof(fake.slots) / sizeof(fake.slots[0]);
  fake.breakpoints.read = read_code;
  fake.breakpoints.write = write_memory;
  fake.breakpoints.arg = &fake;
  for (size_t i = 0U; i < sizeof(fake.memory); i += 4U) {
    fake.memory[i] = 0x00U;
    fake.memory[i + 1U] = 0x00U;
    fake.memory[i + 2U] = 0xa0U;
    fake.memory[i + 3U] = 0xe1U;
  }

  child = fork();
  assert(child >= 0);
  if (child == 0) {
    execlp("gdb-multiarch", "gdb-multiarch", "-nx", "-q", "--batch",
           "-ex", "set architecture arm", "-ex", target_address,
           "-ex", "info threads", "-ex", "thread 2", "-ex", "info registers r0",
           "-ex", "thread 1",
           "-ex", "set $r0 = 0x12345678",
           "-ex", "set $cpsr = 0x8000001f",
           "-ex", "set {unsigned char}120 = 0xab",
           "-ex", "break *8",
           "-ex", "continue", "-ex", "stepi",
           "-ex", "detach", (char *)NULL);
    _exit(127);
  }
  fd = accept(listener, NULL, NULL);
  assert(fd >= 0);
  close(listener);
  assert(gdb_session_init(&session, &target, send_all, &fd, input, sizeof(input),
                          previous, sizeof(previous), reply, sizeof(reply),
                          frame, sizeof(frame)));
  while (recv(fd, &byte, 1U, 0) == 1) {
    gdb_session_event_t event = gdb_session_feed(&session, byte);
    assert(event != GDB_SESSION_ERROR && event != GDB_SESSION_INTERRUPT);
    if (event == GDB_SESSION_RESUME) assert(gdb_session_report_stop(&session, 5U));
    if (event == GDB_SESSION_DETACH) break;
  }
  close(fd);
  assert(waitpid(child, &status, 0) == child);
  assert(WIFEXITED(status) && WEXITSTATUS(status) == 0);
  assert(fake.detached && fake.memory[120] == 0xabU);
  assert(fake.selected_second);
  assert(fake.resumed == 2U && fake.regs.r[15] == 12U);
  assert(fake.memory[8] == 0x00U && fake.memory[10] == 0xa0U &&
         fake.memory[12] == 0x00U && fake.memory[14] == 0xa0U);
  assert(fake.regs.r[0] == 0x12345678U && fake.regs.cpsr == 0x8000001fU);
  return 0;
}
