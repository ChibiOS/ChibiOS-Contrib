#include <assert.h>
#include <stdbool.h>
#include <stddef.h>

#define CH_H
#define HAL_H
#define LWIP_HDR_TCPIP_H
#define LWIP_HDR_NETIF_H
#define BOARD_IMX23_EVK
#define IMX23_HELLO_SHELL_ONLY 1
#define MSG_OK 0
#define TIME_MS2I(ms) (ms)

typedef int semaphore_t;
struct netif {
  bool up;
  bool link_up;
  void (*status_callback)(struct netif *);
  void (*link_callback)(struct netif *);
};
static struct netif *netif_default;

static void chSemSignal(semaphore_t *sem) { (void)sem; }
static void chSemObjectInit(semaphore_t *sem, int n) { (void)sem; (void)n; }
static int chSemWaitTimeout(semaphore_t *sem, int timeout) {
  (void)sem;
  (void)timeout;
  return MSG_OK;
}
static void tcpip_init(void (*cb)(void *), void *arg) { cb(arg); }
static bool netif_is_up(struct netif *n) { return n->up; }
static bool netif_is_link_up(struct netif *n) { return n->link_up; }
static void netif_set_default(struct netif *n) { netif_default = n; }
static void netif_set_status_callback(struct netif *n,
                                      void (*cb)(struct netif *)) {
  n->status_callback = cb;
}
static void netif_set_link_callback(struct netif *n,
                                    void (*cb)(struct netif *)) {
  n->link_callback = cb;
}

#include "../../../demos/IMX23/RT-IMX23-HELLO/lwip_start.c"

int main(void) {
  struct netif usb = {.up = true};
  struct netif eth = {.up = true, .link_up = true};

  assert(!imx23_lwip_started());
  assert(imx23_lwip_start());
  assert(imx23_lwip_started());
  assert(imx23_lwip_start());

  imx23_lwip_register_usb_route(&usb);
  assert(netif_default == NULL);
  imx23_lwip_register_enc_route(&eth);
  assert(netif_default == &eth);
  usb.link_up = true;
  usb.link_callback(&usb);
  assert(netif_default == &usb);
  eth.link_up = false;
  eth.link_callback(&eth);
  assert(netif_default == &usb);
  usb.link_up = false;
  usb.link_callback(&usb);
  assert(netif_default == NULL);
  eth.link_up = true;
  eth.link_callback(&eth);
  assert(netif_default == &eth);
  usb.link_up = true;
  usb.link_callback(&usb);
  assert(netif_default == &usb);
  usb.up = false;
  usb.status_callback(&usb);
  assert(netif_default == &eth);
  usb.up = true;
  usb.status_callback(&usb);
  assert(netif_default == &usb);

  usb_route = NULL;
  enc_route = NULL;
  netif_default = NULL;
  imx23_lwip_register_enc_route(&eth);
  assert(netif_default == &eth);
  imx23_lwip_register_usb_route(&usb);
  assert(netif_default == &usb);
  usb.link_up = false;
  usb.link_callback(&usb);
  assert(netif_default == &eth);
  return 0;
}
