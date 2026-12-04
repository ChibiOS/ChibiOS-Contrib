/*
    ChibiOS - Copyright (C) 2026 Xael South.

    Licensed under the Apache License, Version 2.0 (the "License");
    you may not use this file except in compliance with the License.
    You may obtain a copy of the License at

        http://www.apache.org/licenses/LICENSE-2.0

    Unless required by applicable law or agreed to in writing, software
    distributed under the License is distributed on an "AS IS" BASIS,
    WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
    See the License for the specific language governing permissions and
    limitations under the License.
*/

/**
 * @file    devices_lib/usb_net/usb_net_lwip.c
 * @brief   lwIP netif glue over a USB RNDIS gadget.
 *
 * @addtogroup USB_NET
 * @{
 */

#include "hal.h"
#include "usb_net_lwip.h"

#include <string.h>

#include "lwip/tcpip.h"
#include "lwip/pbuf.h"
#include "lwip/netif.h"
#include "lwip/netifapi.h"
#include "netif/ethernet.h"
#include "netif/etharp.h"
#include "lwip/prot/ethernet.h"

/*===========================================================================*/
/* Module local definitions.                                                 */
/*===========================================================================*/

#define LINK_POLL_MS            1000U

/* DHCP/llmnr hostname advertised for the RNDIS netif: defaults to the
   board name from board.h, override with -DUSB_NET_LWIP_HOSTNAME="..."
   (keep it a strict hostname, i.e. [A-Za-z0-9-], if your DHCP server
   validates it). */
#ifndef USB_NET_LWIP_HOSTNAME
#define USB_NET_LWIP_HOSTNAME   BOARD_NAME
#endif

/*===========================================================================*/
/* Module local functions.                                                   */
/*===========================================================================*/

/* Copy from the USB buffer before the OUT endpoint is rearmed. */
static void rx_cb(const uint8_t *frame, uint16_t len, void *arg) {
  usb_net_lwip_t *np = (usb_net_lwip_t *)arg;
  unsigned next;

  osalSysLockFromISR();
  next = (np->rx_head + 1U) % USB_NET_RX_SLOTS;
  if (next != np->rx_tail && len <= USB_RNDIS_MAX_FRAME) {
    memcpy(np->rx_frames[np->rx_head], frame, len);
    np->rx_len[np->rx_head] = len;
    np->rx_head = next;
    chBSemSignalI(&np->rx_ready);
  }
  else {
    np->rx_dropped++;
  }
  osalSysUnlockFromISR();
}

/* netif->linkoutput: send one Ethernet frame to the host. Runs in the
   tcpip thread context. */
static err_t low_output(struct netif *netif, struct pbuf *p) {
  usb_net_lwip_t *np = (usb_net_lwip_t *)netif->state;

  if (p->tot_len > sizeof(np->tx_flat)) {
    return ERR_BUF;
  }
  if (p->next == NULL) {
    return usb_rndis_send(np->rndis, p->payload, (uint16_t)p->tot_len)
           ? ERR_OK : ERR_WOULDBLOCK;
  }
  /* Chained pbuf: flatten into the staging buffer. */
  pbuf_copy_partial(p, np->tx_flat, p->tot_len, 0U);
  return usb_rndis_send(np->rndis, np->tx_flat, (uint16_t)p->tot_len)
         ? ERR_OK : ERR_WOULDBLOCK;
}

/* netif init callback, runs in the tcpip thread. */
static err_t netif_init_cb(struct netif *netif) {
  usb_net_lwip_t *np = (usb_net_lwip_t *)netif->state;

  netif->hwaddr_len = ETHARP_HWADDR_LEN;
  memcpy(netif->hwaddr, np->mac, ETHARP_HWADDR_LEN);
  netif->mtu        = 1500U;
  netif->flags      = NETIF_FLAG_BROADCAST | NETIF_FLAG_ETHARP |
                      NETIF_FLAG_ETHERNET;
  netif->name[0]    = 'u';
  netif->name[1]    = 'n';
  netif_set_hostname(netif, USB_NET_LWIP_HOSTNAME);
  netif->output     = etharp_output;
  netif->linkoutput = low_output;
  return ERR_OK;
}

/* Receive frames and update link state outside interrupt context. */
static THD_WORKING_AREA(link_poll_wa, 2048U);
static THD_FUNCTION(link_poll_thread, arg) {
  usb_net_lwip_t *np = (usb_net_lwip_t *)arg;
  bool link_up = false;

  chRegSetThreadName("rndis_link");
  while (true) {
    bool up = usb_rndis_link_up(np->rndis);
    if (up != link_up) {
      err_t err = up ? netifapi_netif_set_link_up(&np->netif) :
                       netifapi_netif_set_link_down(&np->netif);
      if (err == ERR_OK) link_up = up;
    }
    while (true) {
      unsigned slot;
      uint16_t len;
      struct pbuf *p;

      chSysLock();
      if (np->rx_tail == np->rx_head) {
        chSysUnlock();
        break;
      }
      slot = np->rx_tail;
      len = np->rx_len[slot];
      chSysUnlock();
      p = pbuf_alloc(PBUF_RAW, len, PBUF_RAM);
      if (p != NULL && pbuf_take(p, np->rx_frames[slot], len) != ERR_OK) {
        pbuf_free(p);
        p = NULL;
      }
      chSysLock();
      np->rx_tail = (slot + 1U) % USB_NET_RX_SLOTS;
      if (p == NULL) np->rx_dropped++;
      chSysUnlock();
      if (p != NULL && tcpip_inpkt(p, &np->netif, ethernet_input) != ERR_OK) {
        pbuf_free(p);
        chSysLock();
        np->rx_dropped++;
        chSysUnlock();
      }
    }
    (void)chBSemWaitTimeout(&np->rx_ready, TIME_MS2I(LINK_POLL_MS));
  }
}

/*===========================================================================*/
/* Module exported functions.                                                */
/*===========================================================================*/

err_t usb_net_lwip_init(usb_net_lwip_t *np, usb_rndis_t *rp, USBDriver *usbp,
                       const uint8_t device_mac[6], const uint8_t host_mac[6],
                       const ip4_addr_t *ip, const ip4_addr_t *nm,
                       const ip4_addr_t *gw, bool make_default) {
  err_t err;

  if (memcmp(device_mac, host_mac, 6U) == 0) return ERR_ARG;
  memset(np, 0, sizeof(*np));
  chBSemObjectInit(&np->rx_ready, true);
  np->rndis = rp;
  memcpy(np->mac, device_mac, sizeof(np->mac));
  ip4_addr_copy(np->ipaddr, *ip);
  ip4_addr_copy(np->netmask, *nm);
  ip4_addr_copy(np->gw, *gw);

  /* RNDIS gadget with our RX callback. */
  usb_rndis_init(rp, usbp, host_mac, rx_cb, np);

  err = netifapi_netif_add(&np->netif, &np->ipaddr, &np->netmask, &np->gw,
                           np, netif_init_cb, tcpip_input);
  if (err != ERR_OK) return err;
  err = netifapi_netif_set_up(&np->netif);
  if (err == ERR_OK && make_default) err = netifapi_netif_set_default(&np->netif);
  if (err != ERR_OK) {
    err_t remove_err = netifapi_netif_remove(&np->netif);
    return remove_err != ERR_OK ? remove_err : err;
  }

  /* Bring up the USB device. */
  if (!usb_rndis_start(rp)) {
    err_t remove_err = netifapi_netif_remove(&np->netif);
    return remove_err != ERR_OK ? remove_err : ERR_IF;
  }

  chThdCreateStatic(link_poll_wa, sizeof(link_poll_wa),
                    NORMALPRIO - 1U, link_poll_thread, np);
  return ERR_OK;
}

struct netif *usb_net_lwip_netif(usb_net_lwip_t *np) {

  return &np->netif;
}

/** @} */
