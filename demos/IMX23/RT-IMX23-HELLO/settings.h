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

#ifndef IMX23_DEMO_SETTINGS_H
#define IMX23_DEMO_SETTINGS_H

#include "hal.h"
#include "lwip/ip4_addr.h"

typedef struct {
  ip4_addr_t ip;
  ip4_addr_t netmask;
  ip4_addr_t gateway;
  ip4_addr_t tftp_server;
  ip4_addr_t syslog_server;
  uint8_t mac[6];
} imx23_settings_t;

void imx23_settings_init(void);
void imx23_settings_snapshot(imx23_settings_t *out);
void imx23_settings_cmd(BaseSequentialStream *chp, int argc, char *argv[]);

#endif
