#ifndef IMX23_LWIP_START_H
#define IMX23_LWIP_START_H

#include <stdbool.h>

bool imx23_lwip_start(void);
bool imx23_lwip_started(void);

#if defined(BOARD_IMX23_EVK) && IMX23_HELLO_SHELL_ONLY
struct netif;
/* Register through netifapi_netif_common, on the TCP/IP thread. */
void imx23_lwip_register_usb_route(struct netif *netif);
void imx23_lwip_register_enc_route(struct netif *netif);
#endif

#endif
