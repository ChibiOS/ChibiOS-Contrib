#include <assert.h>
#include <string.h>

#include "gdb_arm.h"
#include "gdb_target.h"

typedef struct {
  uint8_t memory[16];
  uint8_t regs[4];
  unsigned writes;
  unsigned breakpoints;
  bool step;
  bool has_address;
  uint64_t address;
  uint64_t selected;
} fake_t;

static bool regs_read(void *arg, uint8_t *out, size_t cap, size_t *n) {
  fake_t *f = arg;
  if (cap < sizeof(f->regs)) return false;
  memcpy(out, f->regs, sizeof(f->regs));
  *n = sizeof(f->regs);
  return true;
}

static bool regs_write(void *arg, const uint8_t *data, size_t n) {
  fake_t *f = arg;
  if (n != sizeof(f->regs)) return false;
  memcpy(f->regs, data, n);
  f->writes++;
  return true;
}

static bool memory_read(void *arg, uint64_t addr, uint8_t *out, size_t n) {
  fake_t *f = arg;
  if (addr > sizeof(f->memory) || n > sizeof(f->memory) - (size_t)addr)
    return false;
  memcpy(out, f->memory + (size_t)addr, n);
  return true;
}

static bool memory_write(void *arg, uint64_t addr, const uint8_t *data, size_t n) {
  fake_t *f = arg;
  if (addr > sizeof(f->memory) || n > sizeof(f->memory) - (size_t)addr)
    return false;
  memcpy(f->memory + (size_t)addr, data, n);
  f->writes++;
  return true;
}

static bool breakpoint(void *arg, bool insert, uint64_t addr, size_t kind) {
  fake_t *f = arg;
  if (addr >= sizeof(f->memory) || kind != 4U) return false;
  f->breakpoints = insert ? 1U : 0U;
  return true;
}

static bool resume(void *arg, bool step, bool has_addr, uint64_t addr) {
  fake_t *f = arg;
  f->step = step;
  f->has_address = has_addr;
  f->address = addr;
  return true;
}

static bool detach(void *arg) {
  fake_t *f = arg;
  f->breakpoints = 0U;
  return true;
}

static gdb_thread_result_t thread_at(void *arg, size_t index, uint64_t *id) {
  static const uint64_t ids[] = {1U, 0x1234U, 0x12345678U};
  (void)arg;
  if (index >= sizeof(ids) / sizeof(ids[0])) return GDB_THREAD_END;
  *id = ids[index];
  return GDB_THREAD_ITEM;
}

static bool current_thread(void *arg, uint64_t *id) {
  (void)arg;
  *id = 1U;
  return true;
}

static bool select_thread(void *arg, bool for_continue, uint64_t id) {
  fake_t *f = arg;
  if (for_continue) return id == 0U || id == UINT64_MAX;
  if (id != 0U && id != 1U && id != 0x1234U && id != 0x12345678U)
    return false;
  f->selected = id == 0U ? 1U : id;
  return true;
}

static bool thread_info(void *arg, uint64_t id, uint8_t *out, size_t cap,
                        size_t *n) {
  (void)arg;
  if (id != 0x1234U || cap < 4U) return false;
  memcpy(out, "test", 4U);
  *n = 4U;
  return true;
}

static bool partial_regs(void *arg, uint8_t *out, uint8_t *valid, size_t cap,
                         size_t *n) {
  fake_t *f = arg;
  if (cap < sizeof(f->regs)) return false;
  memcpy(out, f->regs, sizeof(f->regs));
  memset(valid, 1, sizeof(f->regs));
  if (f->selected == 0x1234U) valid[1] = valid[2] = 0U;
  *n = sizeof(f->regs);
  return true;
}

typedef struct {
  uint8_t bytes[16];
  uint64_t fail_address;
  bool fail_write;
} code_memory_t;

static bool code_read(void *arg, uint64_t addr, uint8_t *out, size_t n) {
  code_memory_t *m = arg;
  if (addr > sizeof(m->bytes) || n > sizeof(m->bytes) - (size_t)addr)
    return false;
  memcpy(out, m->bytes + (size_t)addr, n);
  return true;
}

static bool code_write(void *arg, uint64_t addr, const uint8_t *data, size_t n) {
  code_memory_t *m = arg;
  if ((m->fail_write && addr == m->fail_address) ||
      addr > sizeof(m->bytes) || n > sizeof(m->bytes) - (size_t)addr)
    return false;
  memcpy(m->bytes + (size_t)addr, data, n);
  return true;
}

static bool code_allowed(void *arg, uint64_t addr, size_t n) {
  (void)arg;
  return addr + n <= 5U || addr >= 7U;
}

static void check_arm_breakpoints(void) {
  code_memory_t memory = {{0}, 0U, false};
  gdb_arm_breakpoint_t slots[2] = {{0}};
  gdb_arm_breakpoints_t b = {
    .slots = slots, .count = 2U, .read = code_read, .write = code_write,
    .arg = &memory
  };
  uint8_t original[sizeof(memory.bytes)], readback[6];
  size_t i;

  for (i = 0U; i < sizeof(memory.bytes); i++) memory.bytes[i] = (uint8_t)i;
  memcpy(original, memory.bytes, sizeof(original));
  assert(gdb_arm_breakpoint_set(&b, true, 4U, 4U));
  assert(gdb_arm_breakpoint_set(&b, true, 4U, 4U));
  assert(gdb_arm_breakpoint_set(&b, true, 10U, 2U));
  assert(gdb_arm_breakpoint_present(&b, 4U, 4U));
  assert(gdb_arm_breakpoint_present(&b, 10U, 2U));
  assert(memcmp(memory.bytes + 4U, "\xf0\x00\xf0\xe7", 4U) == 0);
  assert(memcmp(memory.bytes + 10U, "\x00\xde", 2U) == 0);
  assert(!gdb_arm_breakpoint_set(&b, true, 6U, 2U));
  assert(!gdb_arm_breakpoint_set(&b, true, 12U, 4U));
  assert(!gdb_arm_breakpoint_set(&b, true, 3U, 2U));
  assert(!gdb_arm_breakpoint_set(&b, true, UINT64_C(0x100000000), 4U));
  memcpy(readback, memory.bytes + 6U, sizeof(readback));
  assert(gdb_arm_breakpoint_overlay(&b, 6U, readback, sizeof(readback)));
  assert(memcmp(readback, original + 6U, sizeof(readback)) == 0);

  memory.bytes[4] ^= 1U;
  assert(!gdb_arm_breakpoint_set(&b, true, 4U, 4U));
  assert(!gdb_arm_breakpoint_set(&b, false, 4U, 4U));
  assert(gdb_arm_breakpoint_present(&b, 4U, 4U));
  memory.bytes[4] ^= 1U;
  memory.fail_address = 4U;
  memory.fail_write = true;
  assert(!gdb_arm_breakpoint_clear(&b));
  assert(gdb_arm_breakpoint_present(&b, 4U, 4U));
  assert(!gdb_arm_breakpoint_present(&b, 10U, 2U));
  assert(memcmp(memory.bytes + 10U, original + 10U, 2U) == 0);
  memory.fail_write = false;
  assert(gdb_arm_breakpoint_clear(&b));
  assert(memcmp(memory.bytes, original, sizeof(original)) == 0);

  memory.fail_address = 4U;
  memory.fail_write = true;
  assert(!gdb_arm_breakpoint_set(&b, true, 4U, 4U));
  assert(!gdb_arm_breakpoint_present(&b, 4U, 4U));
  assert(memcmp(memory.bytes, original, sizeof(original)) == 0);

  memory.fail_write = false;
  b.allowed = code_allowed;
  assert(!gdb_arm_breakpoint_set(&b, true, 4U, 4U));
  assert(!gdb_arm_breakpoint_set(&b, true, 6U, 2U));
  assert(memcmp(memory.bytes, original, sizeof(original)) == 0);
  assert(gdb_arm_breakpoint_set(&b, true, 2U, 2U));
  assert(gdb_arm_breakpoint_set(&b, true, 8U, 4U));
  b.allowed = NULL;
  assert(gdb_arm_breakpoint_set(&b, false, 2U, 2U));
  assert(gdb_arm_breakpoint_set(&b, true, 4U, 4U));
  b.allowed = code_allowed;
  assert(!gdb_arm_breakpoint_set(&b, true, 4U, 4U));
  assert(gdb_arm_breakpoint_clear(&b));
  assert(memcmp(memory.bytes, original, sizeof(original)) == 0);
}

static void check(gdb_target_t *t, const char *cmd, const char *expected,
                  gdb_command_action_t expected_action) {
  uint8_t out[128];
  size_t n;
  gdb_command_action_t action;
  assert(gdb_target_command(t, (const uint8_t *)cmd, strlen(cmd),
                            out, sizeof(out), &n, &action));
  assert(action == expected_action && n == strlen(expected));
  assert(memcmp(out, expected, n) == 0);
}

int main(void) {
  static const gdb_target_ops_t ops = {
    .read_registers = regs_read,
    .write_registers = regs_write,
    .read_memory = memory_read,
    .write_memory = memory_write,
    .breakpoint = breakpoint,
    .prepare_resume = resume,
    .detach = detach
  };
  static const gdb_target_ops_t thread_ops = {
    .thread_at = thread_at,
    .current_thread = current_thread,
    .select_thread = select_thread,
    .thread_info = thread_info,
    .read_registers_partial = partial_regs
  };
  fake_t fake = {.regs = {0x12, 0x34, 0x56, 0x78}};
  uint8_t scratch[32], out[1];
  size_t n;
  gdb_command_action_t action;
  gdb_target_t target = {.ops = &ops, .arg = &fake, .scratch = scratch,
                         .scratch_size = sizeof(scratch), .packet_size = 256U,
                         .stop_signal = 5U};
  gdb_arm_context_t arm = {{0}, 0}, decoded = {{0}, 0};
  uint8_t registers[GDB_ARM_REGISTER_BYTES];

  check_arm_breakpoints();
  for (size_t i = 0U; i < 16U; i++) arm.r[i] = 0x12345600U + (uint32_t)i;
  arm.cpsr = 0x8000001fU;
  assert(!gdb_arm_encode_registers(&arm, registers, sizeof(registers) - 1U));
  assert(gdb_arm_encode_registers(&arm, registers, sizeof(registers)));
  assert(registers[0] == 0x00U && registers[1] == 0x56U &&
         registers[2] == 0x34U && registers[3] == 0x12U);
  assert(registers[64] == 0x1fU && registers[67] == 0x80U);
  decoded.r[0] = 0xdeadbeefU;
  assert(!gdb_arm_decode_registers(&decoded, registers, sizeof(registers) - 1U));
  assert(decoded.r[0] == 0xdeadbeefU);
  assert(gdb_arm_decode_registers(&decoded, registers, sizeof(registers)));
  for (size_t i = 0U; i < 16U; i++) assert(decoded.r[i] == arm.r[i]);
  assert(decoded.cpsr == arm.cpsr);

  check(&target, "qSupported:multiprocess+", "PacketSize=100", GDB_COMMAND_REPLY);
  target.target_xml = "abcdef";
  check(&target, "qSupported", "PacketSize=100;qXfer:features:read+",
        GDB_COMMAND_REPLY);
  check(&target, "qXfer:features:read:target.xml:0,3", "mabc", GDB_COMMAND_REPLY);
  check(&target, "qXfer:features:read:target.xml:3,8", "ldef", GDB_COMMAND_REPLY);
  check(&target, "qXfer:features:read:target.xml:6,8", "l", GDB_COMMAND_REPLY);
  check(&target, "qXfer:features:read:target.xml:ffffffffffffffff,8", "l",
        GDB_COMMAND_REPLY);
  check(&target, "qXfer:features:read:target.xml:10000000000000000,8", "E01",
        GDB_COMMAND_REPLY);
  check(&target, "qXfer:features:read:target.xml:0,z", "E01", GDB_COMMAND_REPLY);
  {
    uint8_t short_reply[3];
    const char *request = "qXfer:features:read:target.xml:0,6";
    assert(gdb_target_command(&target, (const uint8_t *)request, strlen(request),
                              short_reply, sizeof(short_reply), &n, &action));
    assert(n == 3U && memcmp(short_reply, "mab", 3U) == 0);
  }
  target.target_xml = NULL;
  check(&target, "qXfer:features:read:target.xml:0,3", "", GDB_COMMAND_REPLY);
  check(&target, "?", "S05", GDB_COMMAND_REPLY);
  check(&target, "g", "12345678", GDB_COMMAND_REPLY);
  check(&target, "G01020304", "OK", GDB_COMMAND_REPLY);
  check(&target, "g", "01020304", GDB_COMMAND_REPLY);
  check(&target, "G01020z04", "E01", GDB_COMMAND_REPLY);
  assert(fake.writes == 1U);
  check(&target, "M2,4:deadbeef", "OK", GDB_COMMAND_REPLY);
  check(&target, "m2,4", "deadbeef", GDB_COMMAND_REPLY);
  check(&target, "M2,4:deadbeeg", "E01", GDB_COMMAND_REPLY);
  check(&target, "M2,4:deadbe", "E01", GDB_COMMAND_REPLY);
  check(&target, "mffffffffffffffff,2", "E01", GDB_COMMAND_REPLY);
  check(&target, "m10000000000000000,1", "E01", GDB_COMMAND_REPLY);
  check(&target, "mf,2", "E01", GDB_COMMAND_REPLY);
  assert(fake.writes == 2U);
  check(&target, "Z0,4,4", "OK", GDB_COMMAND_REPLY);
  assert(fake.breakpoints == 1U);
  check(&target, "z0,4,4", "OK", GDB_COMMAND_REPLY);
  assert(fake.breakpoints == 0U);
  check(&target, "Z1,4,4", "", GDB_COMMAND_REPLY);
  check(&target, "s10", "", GDB_COMMAND_RESUME);
  assert(fake.step && fake.has_address && fake.address == 16U);
  check(&target, "c", "", GDB_COMMAND_RESUME);
  assert(!fake.step && !fake.has_address);
  check(&target, "c10z", "E01", GDB_COMMAND_REPLY);
  check(&target, "D", "OK", GDB_COMMAND_DETACH);
  assert(!gdb_target_command(&target, (const uint8_t *)"?", 1U,
                             out, sizeof(out), &n, &action));
  assert(!gdb_target_command(&target, (const uint8_t *)"M2,1:11", 7U,
                             out, sizeof(out), &n, &action));
  assert(fake.writes == 2U);
  target.ops = &thread_ops;
  check(&target, "?", "T05thread:1;", GDB_COMMAND_REPLY);
  check(&target, "qC", "QC1", GDB_COMMAND_REPLY);
  check(&target, "qfThreadInfo", "m1,1234,12345678", GDB_COMMAND_REPLY);
  check(&target, "qsThreadInfo", "l", GDB_COMMAND_REPLY);
  check(&target, "qThreadExtraInfo,1234", "74657374", GDB_COMMAND_REPLY);
  check(&target, "qThreadExtraInfo,22", "E01", GDB_COMMAND_REPLY);
  check(&target, "T1234", "OK", GDB_COMMAND_REPLY);
  check(&target, "T22", "E01", GDB_COMMAND_REPLY);
  check(&target, "Hg1234", "OK", GDB_COMMAND_REPLY);
  check(&target, "g", "01xxxx04", GDB_COMMAND_REPLY);
  check(&target, "Hg22", "E01", GDB_COMMAND_REPLY);
  check(&target, "Hc-1", "OK", GDB_COMMAND_REPLY);
  check(&target, "Hc1234", "E01", GDB_COMMAND_REPLY);
  {
    uint8_t short_reply[7];
    const char *request = "qfThreadInfo";
    assert(gdb_target_command(&target, (const uint8_t *)request, strlen(request),
                              short_reply, sizeof(short_reply), &n, &action));
    assert(n == 7U && memcmp(short_reply, "m1,1234", 7U) == 0);
    check(&target, "qsThreadInfo", "m12345678", GDB_COMMAND_REPLY);
  }
  return 0;
}
