#include <assert.h>
#include <string.h>

#include "gdb_rsp.h"

static gdb_rsp_event_t feed(gdb_rsp_decoder_t *d, const uint8_t *s, size_t n) {
  gdb_rsp_event_t event = GDB_RSP_NONE;
  for (size_t i = 0; i < n; i++) event = gdb_rsp_decode(d, s[i]);
  return event;
}

int main(void) {
  static const uint8_t payload[] = {'m', '$', '#', '}', '*', 0U};
  uint8_t decoded[16], wire[64], small[1];
  size_t n;
  gdb_rsp_decoder_t d;

  gdb_rsp_decoder_init(&d, decoded, sizeof(decoded));
  assert(gdb_rsp_decode(&d, '+') == GDB_RSP_ACK);
  assert(gdb_rsp_decode(&d, '-') == GDB_RSP_NACK);
  assert(gdb_rsp_decode(&d, 3U) == GDB_RSP_INTERRUPT);
  assert(gdb_rsp_encode((const uint8_t *)"q", 1U, wire, sizeof(wire), &n));
  assert(n == 5U && memcmp(wire, "$q#71", n) == 0);
  assert(gdb_rsp_encode(payload, sizeof(payload), wire, sizeof(wire), &n));
  assert(feed(&d, wire, n) == GDB_RSP_PACKET);
  assert(d.length == sizeof(payload) && memcmp(decoded, payload, d.length) == 0);
  wire[n - 1U] = (wire[n - 1U] == '0') ? '1' : '0';
  assert(feed(&d, wire, n) == GDB_RSP_INVALID);
  assert(feed(&d, (const uint8_t *)"$q#71", 5U) == GDB_RSP_PACKET);
  assert(d.length == 1U && decoded[0] == 'q');
  assert(feed(&d, (const uint8_t *)"$q#xz", 5U) != GDB_RSP_PACKET);
  assert(feed(&d, (const uint8_t *)"$a* #ab", 7U) == GDB_RSP_INVALID);
  assert(feed(&d, (const uint8_t *)"$junk$q#71", 10U) == GDB_RSP_PACKET);
  gdb_rsp_decoder_init(&d, small, sizeof(small));
  assert(feed(&d, (const uint8_t *)"$ab#c3", 6U) == GDB_RSP_OVERFLOW);
  assert(gdb_rsp_encode(payload, sizeof(payload), wire, sizeof(wire), &n));
  assert(!gdb_rsp_encode(payload, sizeof(payload), wire, n - 1U, &n));
  assert(n == 0U);
  return 0;
}
