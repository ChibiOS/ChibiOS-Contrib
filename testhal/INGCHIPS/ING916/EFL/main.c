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
 * Flash (EFL) driver test for the ING916 port.
 *
 * Writes ONLY the last sector of the driver's settings area (0x02076000 with
 * the default window), which the stock P75 firmware uses for its own
 * settings: going back to the stock firmware afterwards may reset some of
 * its settings.
 *
 * Reported, like the self-test, by when the keyboard jumps to the vendor
 * bootloader (USB 36b0:33ff):
 *
 *   ~4-5 s after power-up  all tests passed
 *   ~10-12 s               a test failed (number in efl_result.failed_test,
 *                          readable over SWD)
 *   under 1 s              a fault, assertion or ChibiOS halt
 *   ~20 s                  a test hung (guard thread)
 *
 * Do not flash this without a recovery path (SWD or the ING916 ROM loader),
 * see README.md.
 */

#include <string.h>

#include "ch.h"
#include "hal.h"
#include "ing916_gen_os.h"
#include "ing916_rescue.h"

#define PASS_DELAY_MS               3000U
#define FAIL_DELAY_MS               10000U
#define GUARD_TIMEOUT_MS            20000U

/* Readable over SWD after a run.*/
volatile struct {
  uint32_t  magic;          /* 0x45464C31 "EFL1" once main() ran.*/
  uint32_t  failed_test;    /* 0 = all passed.*/
  uint32_t  hclk;
  uint32_t  erase_cycles;   /* Core cycles for one sector erase.*/
  uint32_t  erase_ticks;    /* System ticks counted during it.*/
  uint32_t  program_cycles; /* Core cycles for the 300-byte program.*/
} efl_result __attribute__((section(".ram0")));

/* Runs on the platform's stack, before the platform starts the OS.*/
void ing916_app_init(void) {

  ing916RescueInit();
}

/*===========================================================================*/
/* Guard thread: jumps to the bootloader if the tests never finish.          */
/*===========================================================================*/

static binary_semaphore_t tests_done;

static THD_WORKING_AREA(wa_guard, 256);
static THD_FUNCTION(guard_thread, arg) {

  (void)arg;
  chRegSetThreadName("guard");
  if (chBSemWaitTimeout(&tests_done, TIME_MS2I(GUARD_TIMEOUT_MS)) == MSG_TIMEOUT) {
    ing916JumpToBootloader();
  }
}

/*===========================================================================*/
/* Helpers.                                                                  */
/*===========================================================================*/

static BaseFlash *flash;
static const flash_descriptor_t *desc;

/* Source data kept in flash, to check that programming from flash works.*/
static const uint8_t flash_source[16] = {
  0xA5, 0x5A, 0x00, 0xFF, 0x01, 0x02, 0x04, 0x08,
  0x10, 0x20, 0x40, 0x80, 0xC3, 0x3C, 0x96, 0x69
};

static uint8_t pattern(size_t i) {

  return (uint8_t)((i * 7U) + 1U);
}

static uint32_t sector_sum(flash_sector_t sector) {
  const uint32_t *p = (const uint32_t *)(desc->address +
                                         flashGetSectorOffset(flash, sector));
  uint32_t i, sum = 0U;

  for (i = 0U; i < desc->sectors_size / 4U; i++) {
    sum = (sum << 1 | sum >> 31) ^ p[i];
  }
  return sum;
}

static bool erased(flash_offset_t offset, size_t n) {
  const uint8_t *p = desc->address + offset;

  while (n-- > 0U) {
    if (*p++ != 0xFFU) {
      return false;
    }
  }
  return true;
}

static bool erase(flash_sector_t sector) {

  if (flashStartEraseSector(flash, sector) != FLASH_NO_ERROR) {
    return false;
  }
  return flashWaitErase(flash) == FLASH_NO_ERROR;
}

/*===========================================================================*/
/* Main.                                                                     */
/*===========================================================================*/

static void finish(uint32_t failed_test) {

  efl_result.failed_test = failed_test;
  chBSemSignal(&tests_done);
  chThdSleepMilliseconds(failed_test == 0U ? PASS_DELAY_MS : FAIL_DELAY_MS);
  ing916JumpToBootloader();
}

static uint32_t run_tests(void) {
  static uint8_t buf[300];
  flash_sector_t sector, neighbour;
  flash_offset_t base;
  uint32_t neighbour_sum, t0;
  systime_t s0;
  size_t i;

  flash = (BaseFlash *)&EFLD1;
  eflStart(&EFLD1, NULL);
  desc = flashGetDescriptor(flash);

  /* 1: the descriptor is the settings window.*/
  if ((desc->address != (uint8_t *)ING916_EFL_BASE) ||
      (desc->size != ING916_EFL_SIZE) ||
      (desc->sectors_size != ING916_FLASH_SECTOR_SIZE) ||
      (desc->sectors_count < 2U) ||
      ((desc->attributes & FLASH_ATTR_ERASED_IS_ONE) == 0U)) {
    return 1U;
  }
  sector    = desc->sectors_count - 1U;
  neighbour = sector - 1U;
  base      = flashGetSectorOffset(flash, sector);
  neighbour_sum = sector_sum(neighbour);

  /* 2: sector erase, timed, then verified two ways.*/
  s0 = chVTGetSystemTimeX();
  t0 = DWT->CYCCNT;
  if (!erase(sector)) {
    return 2U;
  }
  efl_result.erase_cycles = DWT->CYCCNT - t0;
  efl_result.erase_ticks  = (uint32_t)chTimeDiffX(s0, chVTGetSystemTimeX());
  if ((flashVerifyErase(flash, sector) != FLASH_NO_ERROR) ||
      !erased(base, desc->sectors_size)) {
    return 2U;
  }

  /* 3: 2-byte write, the size QMK's wear leveling uses, read back from
     the memory map and through the driver.*/
  buf[0] = 0x12U;
  buf[1] = 0x34U;
  if (flashProgram(flash, base, 2U, buf) != FLASH_NO_ERROR) {
    return 3U;
  }
  memset(buf, 0, 2U);
  if ((flashRead(flash, base, 2U, buf) != FLASH_NO_ERROR) ||
      (buf[0] != 0x12U) || (buf[1] != 0x34U) ||
      (memcmp(desc->address + base, buf, 2U) != 0)) {
    return 3U;
  }

  /* 4: unaligned 3-byte write leaves its neighbours erased.*/
  buf[0] = 0xDEU;
  buf[1] = 0xADU;
  buf[2] = 0x42U;
  if ((flashProgram(flash, base + 5U, 3U, buf) != FLASH_NO_ERROR) ||
      (memcmp(desc->address + base + 5U, buf, 3U) != 0) ||
      !erased(base + 2U, 3U) || !erased(base + 8U, 8U)) {
    return 4U;
  }

  /* 5: 300 bytes across a 256-byte page boundary, timed.*/
  for (i = 0U; i < sizeof buf; i++) {
    buf[i] = pattern(i);
  }
  t0 = DWT->CYCCNT;
  if (flashProgram(flash, base + 200U, sizeof buf, buf) != FLASH_NO_ERROR) {
    return 5U;
  }
  efl_result.program_cycles = DWT->CYCCNT - t0;
  for (i = 0U; i < sizeof buf; i++) {
    if (desc->address[base + 200U + i] != pattern(i)) {
      return 5U;
    }
  }

  /* 6: clearing more bits of a written byte works (0x34 -> 0x30), setting
     a bit back to 1 is refused and leaves the byte as it was.*/
  buf[0] = 0x30U;
  if ((flashProgram(flash, base + 1U, 1U, buf) != FLASH_NO_ERROR) ||
      (desc->address[base + 1U] != 0x30U)) {
    return 6U;
  }
  buf[0] = 0x35U;
  if ((flashProgram(flash, base + 1U, 1U, buf) != FLASH_ERROR_PROGRAM) ||
      (desc->address[base + 1U] != 0x30U)) {
    return 6U;
  }

  /* 7: source data in flash (the driver copies it to RAM first).*/
  if ((flashProgram(flash, base + 1024U, sizeof flash_source,
                    flash_source) != FLASH_NO_ERROR) ||
      (memcmp(desc->address + base + 1024U, flash_source,
              sizeof flash_source) != 0)) {
    return 7U;
  }

  /* 8: erase again, the sector is clean.*/
  if (!erase(sector) || !erased(base, desc->sectors_size)) {
    return 8U;
  }

  /* 9: the neighbouring sector was not touched.*/
  if (sector_sum(neighbour) != neighbour_sum) {
    return 9U;
  }

  eflStop(&EFLD1);
  return 0U;
}

int main(void) {

  halInit();
  chSysInit();

  efl_result.magic = 0x45464C31U;
  efl_result.failed_test = 0xFFFFFFFFU;
  efl_result.hclk = ing916GetHClk();

  chBSemObjectInit(&tests_done, true);
  (void)chThdCreateStatic(wa_guard, sizeof wa_guard, HIGHPRIO, guard_thread, NULL);

  /* Leaves time to see the keyboard drop off the bus before the result.*/
  chThdSleepMilliseconds(500);

  finish(run_tests());
  return 0;
}
