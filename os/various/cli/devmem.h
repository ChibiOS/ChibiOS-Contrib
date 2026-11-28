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
 * @file    cli/devmem.h
 * @brief   Linux-style "devmem" debug command (physical memory read/write).
 *
 * @details Usage (same as Linux devmem):
 *            devmem ADDR [WIDTH [VALUE]]
 *          ADDR  - physical address, parsed with strtoul base 0 (0x... ok)
 *          WIDTH - 8, 16, 32 (default) or 64
 *          VALUE - if present, write it to ADDR; otherwise read and print
 *
 *          Bare-metal /dev/mem equivalent: with the MMU off (or identity
 *          mapped) a physical address is dereferenced directly. Use with
 *          care - there is no protection domain.
 *
 *          Register in a shell table with:
 *            CLI_SHELL_ENTRY(cli_cmd_devmem, "devmem")
 *          and for xshell with:
 *            CLI_XSHELL_ENTRY(cli_cmd_devmem, "devmem")
 *
 * @addtogroup CLI_DEVMEM
 * @{
 */

#ifndef CLI_DEVMEM_H
#define CLI_DEVMEM_H

#include "cli.h"

#ifdef __cplusplus
extern "C" {
#endif
  void cli_cmd_devmem(BaseSequentialStream *chp, int argc, char *argv[]);
#if CLI_HAS_XSHELL
  /* xshell adapter (defined in devmem.c), for CLI_XSHELL_ENTRY(). */
  void cli_xshell_cli_cmd_devmem(xshell_t *xshp, int argc, char *argv[],
                                 char *envp[]);
#endif
#ifdef __cplusplus
}
#endif

#endif /* CLI_DEVMEM_H */

/** @} */
