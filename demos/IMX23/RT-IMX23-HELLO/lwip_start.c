#include "ch.h"
#include "hal.h"
#include "lwip/tcpip.h"
#include "lwip/netif.h"
#include "lwip_start.h"

static semaphore_t ready;
static bool started;
static bool starting;

#if defined(BOARD_IMX23_EVK) && IMX23_HELLO_SHELL_ONLY
static struct netif *usb_route;
static struct netif *enc_route;

static void update_default_route(struct netif *changed) {
  struct netif *selected = NULL;

  (void)changed;
  if (usb_route != NULL && netif_is_up(usb_route) &&
      netif_is_link_up(usb_route)) {
    selected = usb_route;
  }
  else if (enc_route != NULL && netif_is_up(enc_route) &&
           netif_is_link_up(enc_route)) {
    selected = enc_route;
  }
  if (netif_default != selected) {
    netif_set_default(selected);
  }
}

void imx23_lwip_register_usb_route(struct netif *netif) {
  usb_route = netif;
  netif_set_status_callback(netif, update_default_route);
  netif_set_link_callback(netif, update_default_route);
  update_default_route(netif);
}

void imx23_lwip_register_enc_route(struct netif *netif) {
  enc_route = netif;
  netif_set_status_callback(netif, update_default_route);
  netif_set_link_callback(netif, update_default_route);
  update_default_route(netif);
}
#endif

static void ready_cb(void *arg) {
  (void)arg;
  chSemSignal(&ready);
}

bool imx23_lwip_started(void) {
  return started;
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
