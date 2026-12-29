/*
    ChibiOS port for INGCHIPS ING916 - Copyright (C) 2026 Ricardo Arcos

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


/*
 * USB test for the ING916 port: a USB serial port (CDC-ACM, pid.codes test
 * ID 1209:0001) that echoes back what it receives.
 *
 * What the host sees tells how far it got:
 *
 *   bootloader (36b0:33ff) ~3 s after power-up
 *                          usbStart() failed: the 48 MHz USB clock could not
 *                          be derived from the PLL
 *   1209:0001, then the bootloader ~20 s after power-up
 *                          the device attached but the host never
 *                          configured it (enumeration problem; see dmesg)
 *   /dev/ttyACMx           enumeration works. Typed text comes back
 *                          (bulk OUT and IN work). Sending "boot" jumps to
 *                          the bootloader; so does 60 s without data.
 *   bootloader at once     a fault, assertion or ChibiOS halt (rescue)
 *
 * Do not flash this without a recovery path (SWD or the ING916 ROM loader),
 * see README.md.
 */

#include <string.h>

#include "ch.h"
#include "hal.h"
#include "ing916_gen_os.h"
#include "ing916_rescue.h"
#include "usbcfg.h"
#include "peripheral_sysctrl.h"

#define START_FAIL_DELAY_MS         1500U
#define CONFIGURE_TIMEOUT_MS        20000U
#define IDLE_TIMEOUT_MS             60000U

/* Runs on the platform's stack, before the platform starts the OS.*/
void ing916_app_init(void) {

  ing916RescueInit();
}

/*
 * Leaves for the bootloader: the host sees the device detach, then the USB
 * block is left running with its interrupt masked, as the stock firmware
 * leaves it when it jumps. The soft disconnect alone isn't seen by the host
 * reliably and the bootloader writes the same PHY value, so D+ would never
 * drop: the PHY is turned off for 500 ms, as QMK's GMK68 bootloader_jump()
 * does (see "Leaving for the vendor bootloader" in the README).
 */
static void leave(void) {

  usbDisconnectBus(&USBD1);
  USBD1.otg->GAHBCFG &= ~GAHBCFG_GINTMSK;
  SYSCTRL_USBPhyConfig(0, 0);
  chThdSleepMilliseconds(500);
  usbConnectBus(&USBD1);
  ing916JumpToBootloader();
}

/*
 * Returns true when the received text contains "boot". Keeps the last few
 * characters across reads, so the word can arrive split.
 */
static bool got_boot(const uint8_t *buf, size_t n) {
  static char tail[8];
  size_t len = strlen(tail);
  size_t i;

  for (i = 0U; i < n; i++) {
    if (len == sizeof(tail) - 1U) {
      memmove(tail, tail + 1, len);
      len--;
    }
    tail[len++] = (char)buf[i];
    tail[len] = '\0';
    if (strstr(tail, "boot") != NULL) {
      return true;
    }
  }
  return false;
}

int main(void) {
  static uint8_t buf[64];
  systime_t start, last;

  halInit();
  chSysInit();

  sduObjectInit(&SDU1);
  sduStart(&SDU1, &serusbcfg);

  /* The host sees no device until usbConnectBus(). Connected right after
     usbStart(), as QMK does: with the core started and held disconnected
     for 1.5 s first, the host's first enumeration attempts were stalled
     (no SETUP reached the driver) and only a later bus reset worked.*/
  if (usbStart(serusbcfg.usbp, &usbcfg) != HAL_RET_SUCCESS) {
    chThdSleepMilliseconds(START_FAIL_DELAY_MS);
    ing916JumpToBootloader();
  }
  usbConnectBus(serusbcfg.usbp);

  /* Waits for the host to configure the device.*/
  start = chVTGetSystemTime();
  while (USBD1.state != USB_ACTIVE) {
    if (chVTTimeElapsedSinceX(start) > TIME_MS2I(CONFIGURE_TIMEOUT_MS)) {
      leave();
    }
    chThdSleepMilliseconds(100);
  }

  /* Echo.*/
  last = chVTGetSystemTime();
  while (true) {
    size_t n = chnReadTimeout(&SDU1, buf, sizeof(buf), TIME_MS2I(500));

    if (n > 0U) {
      last = chVTGetSystemTime();
      (void)chnWriteTimeout(&SDU1, buf, n, TIME_MS2I(500));
      if (got_boot(buf, n)) {
        chThdSleepMilliseconds(100);
        leave();
      }
    }
    else if (chVTTimeElapsedSinceX(last) > TIME_MS2I(IDLE_TIMEOUT_MS)) {
      leave();
    }
  }
}
