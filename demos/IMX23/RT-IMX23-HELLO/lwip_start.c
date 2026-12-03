#include "ch.h"
#include "lwip/tcpip.h"
#include "lwip_start.h"

static semaphore_t ready;
static bool started;
static bool starting;

static void ready_cb(void *arg) {
  (void)arg;
  chSemSignal(&ready);
}

bool imx23_lwip_start(void) {
  if (started) return true;
  if (starting) return false;
  starting = true;
  chSemObjectInit(&ready, 0);
  tcpip_init(ready_cb, NULL);
  if (chSemWaitTimeout(&ready, TIME_MS2I(5000U)) != MSG_OK) return false;
  started = true;
  starting = false;
  return true;
}
