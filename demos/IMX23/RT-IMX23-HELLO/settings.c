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

#include "ch.h"
#include "hal.h"
#include "board.h"

#if defined(BOARD_IMX23_EVK) && defined(BOARD_ENC28J60) && IMX23_HELLO_SHELL_ONLY

#include <string.h>

#include "chprintf.h"
#include "settings.h"
#include "syslog.h"

static imx23_settings_t settings;
static mutex_t settings_mutex;

void imx23_settings_init(void) {
  static const uint8_t default_mac[] = { 0x02U, 0x49U, 0x4DU, 0x58U, 0x23U, 0x02U };

  chMtxObjectInit(&settings_mutex);
  IP4_ADDR(&settings.ip, 192, 168, 200, 2);
  IP4_ADDR(&settings.netmask, 255, 255, 255, 0);
  IP4_ADDR(&settings.gateway, 0, 0, 0, 0);
  IP4_ADDR(&settings.tftp_server, 192, 168, 200, 1);
  IP4_ADDR(&settings.syslog_server, 192, 168, 200, 1);
  memcpy(settings.mac, default_mac, sizeof(settings.mac));
}

void imx23_settings_snapshot(imx23_settings_t *out) {
  chMtxLock(&settings_mutex);
  *out = settings;
  chMtxUnlock(&settings_mutex);
}

static int hex_digit(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

static bool parse_mac(const char *text, uint8_t mac[6]) {
  unsigned i;
  uint8_t all = 0U;

  if (strlen(text) != 17U) return false;
  for (i = 0U; i < 6U; i++) {
    int hi = hex_digit(text[i * 3U]);
    int lo = hex_digit(text[i * 3U + 1U]);
    if (hi < 0 || lo < 0 || (i < 5U && text[i * 3U + 2U] != ':')) {
      return false;
    }
    mac[i] = (uint8_t)((hi << 4) | lo);
    all |= mac[i];
  }
  return all != 0U && (mac[0] & 1U) == 0U;
}

static bool print_setting(BaseSequentialStream *chp, const char *name,
                          const imx23_settings_t *s) {
  const ip4_addr_t *ip;
  char value[IP4ADDR_STRLEN_MAX];

  if (strcmp(name, "net.ip") == 0) ip = &s->ip;
  else if (strcmp(name, "net.netmask") == 0) ip = &s->netmask;
  else if (strcmp(name, "net.gateway") == 0) ip = &s->gateway;
  else if (strcmp(name, "tftp.server") == 0) ip = &s->tftp_server;
  else if (strcmp(name, "syslog.server") == 0) ip = &s->syslog_server;
  else if (strcmp(name, "net.mac") == 0) {
    chprintf(chp, "%s = %02x:%02x:%02x:%02x:%02x:%02x\r\n", name,
             (unsigned)s->mac[0], (unsigned)s->mac[1], (unsigned)s->mac[2],
             (unsigned)s->mac[3], (unsigned)s->mac[4], (unsigned)s->mac[5]);
    return true;
  }
  else return false;
  chprintf(chp, "%s = %s\r\n", name, ip4addr_ntoa_r(ip, value, sizeof(value)));
  return true;
}

void imx23_settings_cmd(BaseSequentialStream *chp, int argc, char *argv[]) {
  static const char *const names[] = {
    "net.ip", "net.netmask", "net.gateway", "net.mac", "tftp.server",
    "syslog.server"
  };
  imx23_settings_t snapshot;
  ip4_addr_t address;
  uint8_t mac[6];
  unsigned i;

  if (argc == 1 && strcmp(argv[0], "list") == 0) {
    imx23_settings_snapshot(&snapshot);
    for (i = 0U; i < sizeof(names) / sizeof(names[0]); i++) {
      (void)print_setting(chp, names[i], &snapshot);
    }
    return;
  }
  if (argc == 2 && strcmp(argv[0], "get") == 0) {
    imx23_settings_snapshot(&snapshot);
    if (!print_setting(chp, argv[1], &snapshot)) {
      chprintf(chp, "settings: unknown key %s\r\n", argv[1]);
    }
    return;
  }
  if (argc == 3 && strcmp(argv[0], "set") == 0) {
    bool is_mac = strcmp(argv[1], "net.mac") == 0;
    bool is_ip = strcmp(argv[1], "net.ip") == 0;
    bool is_mask = strcmp(argv[1], "net.netmask") == 0;
    bool is_gateway = strcmp(argv[1], "net.gateway") == 0;
    bool is_server = strcmp(argv[1], "tftp.server") == 0;
    bool is_syslog = strcmp(argv[1], "syslog.server") == 0;

    if (!is_mac && !is_ip && !is_mask && !is_gateway && !is_server && !is_syslog) {
      chprintf(chp, "settings: unknown key %s\r\n", argv[1]);
      return;
    }
    if ((is_mac && !parse_mac(argv[2], mac)) ||
        (!is_mac && (!ip4addr_aton(argv[2], &address) ||
                     (is_mask && !ip4_addr_netmask_valid(address.addr)) ||
                     ((is_ip || is_server || is_syslog) &&
                      (ip4_addr_isany(&address) || ip4_addr_ismulticast(&address) ||
                       address.addr == IPADDR_BROADCAST))))) {
      chprintf(chp, "settings: invalid value for %s\r\n", argv[1]);
      return;
    }
    chMtxLock(&settings_mutex);
    if (is_mac) memcpy(settings.mac, mac, sizeof(settings.mac));
    else if (is_ip) settings.ip = address;
    else if (is_mask) settings.netmask = address;
    else if (is_gateway) settings.gateway = address;
    else if (is_server) settings.tftp_server = address;
    else settings.syslog_server = address;
    chMtxUnlock(&settings_mutex);
    if (is_syslog) cli_syslog_set_server(&address);
    chprintf(chp, "settings: %s updated (RAM only)%s\r\n", argv[1],
             (is_server || is_syslog) ? "" : "; applied on next encnet start");
    return;
  }
  chprintf(chp, "usage: settings list|get <key>|set <key> <value>\r\n");
}

#endif
