/*
    ChibiOS - Copyright (C) 2026 Xael South.

    Licensed under the Apache License, Version 2.0 (the "License");
    you may not use this file except in compliance with the License.
    You may obtain a copy of the License at

        http://www.apache.org/licenses/LICENSE-2.0
*/

#ifndef CLI_SYSLOG_H
#define CLI_SYSLOG_H

#include <stdarg.h>
#include "ch.h"
#include "hal.h"
#include "lwip/ip4_addr.h"
#include "cli.h"

/* Initialize once after the scheduler and device start. The console device is
   owned by the service; the optional flush callback drains its hardware.
   Thread context only: do not call the blocking console or log API from
   interrupt context or the lwIP TCP/IP thread. Set the server and call
   network_ready only after the application's TCP/IP stack is initialized.
   A zero server disables forwarding. History and forwarding are bounded. */
void cli_syslog_init(BaseSequentialStream *device, bool (*flush)(void));
BaseSequentialStream *cli_syslog_console(void);
bool cli_syslog_flush(void);
void cli_syslog_set_server(const ip4_addr_t *server);
void cli_syslog_network_ready(void);
void cli_syslog_vprintf(unsigned severity, const char *fmt, va_list ap);
void cli_syslog_printf(unsigned severity, const char *fmt, ...);
void cli_syslog_cmd(BaseSequentialStream *chp, int argc, char *argv[]);

#if CLI_HAS_XSHELL
void cli_xshell_cli_syslog_cmd(xshell_t *xshp, int argc, char *argv[],
                               char *envp[]);
#endif

#define CLI_SYSLOG_SHELL_CMD CLI_SHELL_ENTRY(cli_syslog_cmd, "syslog")
#define CLI_SYSLOG_XSHELL_CMD CLI_XSHELL_ENTRY(cli_syslog_cmd, "syslog")

#endif
