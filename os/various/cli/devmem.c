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
 * @file    cli/devmem.c
 * @brief   Linux-style "devmem" debug command (physical memory read/write).
 *
 * @addtogroup CLI_DEVMEM
 * @{
 */

#include <string.h>
#include <stdlib.h>

#include "hal.h"
#include "chprintf.h"

#include "cli.h"
#include "devmem.h"

/*===========================================================================*/
/* Module local functions.                                                   */
/*===========================================================================*/

/* Make a just-written value visible to a subsequent read: DSB on ARMv6+,
   drain-write-buffer (CP15) on ARMv5 (e.g. i.MX23 ARM926EJ-S). */
static inline void cli_mem_barrier(void) {

#if defined(__ARM_ARCH) && (__ARM_ARCH >= 6)
  __asm__ volatile ("dsb sy" ::: "memory");
#else
  __asm__ volatile ("mcr p15, 0, %0, c7, c10, 4" :: "r" (0) : "memory");
#endif
}

static bool parse_width(const char *s, unsigned *width) {

  if (strcmp(s, "8") == 0)   { *width = 8U;  return true; }
  if (strcmp(s, "16") == 0)  { *width = 16U; return true; }
  if (strcmp(s, "32") == 0)  { *width = 32U; return true; }
  if (strcmp(s, "64") == 0)  { *width = 64U; return true; }
  return false;
}

/*===========================================================================*/
/* Module exported functions.                                                */
/*===========================================================================*/

/**
 * @brief   devmem command core: read/write a physical memory location.
 *
 *          devmem ADDR [WIDTH [VALUE]]
 *          - no VALUE: read and print "0xADDR: 0xVALUE" (Linux format)
 *          - VALUE:   write, then read back and print
 */
void cli_cmd_devmem(BaseSequentialStream *chp, int argc, char *argv[]) {
  uintptr_t addr;
  unsigned width = 32U;
  uint64_t value;
  bool do_write;

  if (argc < 1) {
    chprintf(chp, "usage: devmem ADDR [WIDTH [VALUE]]\r\n");
    chprintf(chp, "  WIDTH: 8|16|32(default)|64, VALUE: write if present\r\n");
    return;
  }

  addr = (uintptr_t)strtoul(argv[0], NULL, 0);
  if (argc >= 2 && !parse_width(argv[1], &width)) {
    chprintf(chp, "devmem: bad WIDTH '%s' (use 8|16|32|64)\r\n", argv[1]);
    return;
  }
  do_write = (argc >= 3);
  if (do_write) {
    value = strtoull(argv[2], NULL, 0);
  }

  /* Alignment check (Linux devmem enforces this too). */
  if ((addr % (width / 8U)) != 0U) {
    chprintf(chp, "devmem: address 0x%08lx not aligned to %u bits\r\n",
             (unsigned long)addr, width);
    return;
  }

  if (do_write) {
    switch (width) {
    case 8U:  *(volatile uint8_t  *)addr = (uint8_t)value;  break;
    case 16U: *(volatile uint16_t *)addr = (uint16_t)value; break;
    case 64U: *(volatile uint64_t *)addr = value;            break;
    default:  *(volatile uint32_t *)addr = (uint32_t)value; break;
    }
    /* Barrier so the write is visible before the read-back. */
    cli_mem_barrier();
  }

  switch (width) {
  case 8U:
    value = *(volatile uint8_t *)addr;
    chprintf(chp, "0x%08lx: 0x%02lx\r\n", (unsigned long)addr,
             (unsigned long)value);
    break;
  case 16U:
    value = *(volatile uint16_t *)addr;
    chprintf(chp, "0x%08lx: 0x%04lx\r\n", (unsigned long)addr,
             (unsigned long)value);
    break;
  case 64U:
    value = *(volatile uint64_t *)addr;
    chprintf(chp, "0x%08lx: 0x%08lx%08lx\r\n", (unsigned long)addr,
             (unsigned long)(value >> 32), (unsigned long)(uint32_t)value);
    break;
  default:
    value = *(volatile uint32_t *)addr;
    chprintf(chp, "0x%08lx: 0x%08lx\r\n", (unsigned long)addr,
             (unsigned long)value);
    break;
  }
}

CLI_XSHELL_ADAPTER(cli_cmd_devmem)

/** @} */
