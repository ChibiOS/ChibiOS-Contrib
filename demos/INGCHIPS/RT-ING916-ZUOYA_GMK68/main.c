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
 * Self-test for the ING916 ChibiOS port, for a keyboard with no debug output.
 *
 * The result is reported by WHEN the keyboard jumps to the vendor USB
 * bootloader (USB 36b0:33ff), so it can be read with gmk68flash.py and the
 * keyboard can be reflashed right after:
 *
 *   ~4-5 s after power-up  all tests passed
 *   ~10-12 s               a test failed (failing test number in
 *                          selftest_result, readable over SWD)
 *   under 1 s              the system tick does not run, or a fault,
 *                          assertion or ChibiOS halt happened
 *   ~20 s                  a test hung (guard thread)
 *
 * What is NOT covered: a hang with interrupts masked, a fault that the
 * platform does not return from, a fault inside an interrupt if RAM does not
 * survive platform_reset(), and anything that goes wrong before
 * ing916_app_init() runs. Do not flash this without a recovery path (SWD or
 * the ING916 ROM loader), see README.md.
 */

#include "ch.h"
#include "hal.h"
#include "platform_api.h"
#include "ing916_gen_os.h"
#include "ing916_rescue.h"

/*===========================================================================*/
/* Result reporting.                                                         */
/*===========================================================================*/

#define PASS_DELAY_MS               3000U
#define FAIL_DELAY_MS               10000U
#define GUARD_TIMEOUT_MS            20000U

/* Readable over SWD after a run.*/
volatile struct {
  uint32_t  magic;          /* 0x53454C46 "SELF" once main() ran.*/
  uint32_t  failed_test;    /* 0 = all passed.*/
  uint32_t  hclk;
  uint32_t  tick_cycles;    /* Core cycles per 500 ms of system time.*/
  uint32_t  irq_latency;    /* Core cycles, test 4.*/
} selftest_result __attribute__((section(".ram0")));

/* Runs on the platform's stack, before the platform starts the OS.*/
void ing916_app_init(void) {

  ing916RescueInit();
}

/*===========================================================================*/
/* Helpers.                                                                  */
/*===========================================================================*/

static inline uint32_t cycles(void) {

  return DWT->CYCCNT;
}

static bool within_percent(uint32_t value, uint32_t expected, uint32_t pct) {
  uint32_t delta = (uint32_t)(((uint64_t)expected * pct) / 100U);

  return (value + delta >= expected) && (value <= expected + delta);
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
/* Test 3: thread ping-pong.                                                 */
/*===========================================================================*/

#define PINGPONG_ROUNDS             1000U

static binary_semaphore_t ping, pong;

static THD_WORKING_AREA(wa_pong, 256);
static THD_FUNCTION(pong_thread, arg) {
  unsigned i;

  (void)arg;
  chRegSetThreadName("pong");
  for (i = 0U; i < PINGPONG_ROUNDS; i++) {
    if (chBSemWaitTimeout(&ping, TIME_MS2I(100)) != MSG_OK) {
      return;
    }
    chBSemSignal(&pong);
  }
}

static bool test_pingpong(void) {
  unsigned i;
  thread_t *tp;

  chBSemObjectInit(&ping, true);
  chBSemObjectInit(&pong, true);
  tp = chThdCreateStatic(wa_pong, sizeof wa_pong, NORMALPRIO + 1, pong_thread, NULL);
  for (i = 0U; i < PINGPONG_ROUNDS; i++) {
    chBSemSignal(&ping);
    if (chBSemWaitTimeout(&pong, TIME_MS2I(100)) != MSG_OK) {
      return false;
    }
  }
  chThdWait(tp);
  return true;
}

/*===========================================================================*/
/* Tests 4 and 5: interrupts delivered by the platform.                      */
/*===========================================================================*/

/* Test 4: a ChibiOS ISR (prologue/epilogue) registered as a platform IRQ
   callback must preempt the main thread with the thread it wakes.*/
#define TEST_IRQ                    PLATFORM_CB_IRQ_I2S

static binary_semaphore_t irq_sem;
static volatile bool woken;
static volatile uint32_t woken_at;

static ING916_IRQ_HANDLER(test_isr) {

  (void)user_data;
  OSAL_IRQ_PROLOGUE();
  chSysLockFromISR();
  chBSemSignalI(&irq_sem);
  chSysUnlockFromISR();
  OSAL_IRQ_EPILOGUE();
  return 0U;
}

/* Test 5: a handler WITHOUT prologue/epilogue, as the platform's own
   handlers are, must get the woken thread scheduled through
   ing916RequestReschedule().*/
static ING916_IRQ_HANDLER(foreign_isr) {
  bool foreign;

  (void)user_data;
  foreign = ing916ForeignIsrEnter();
  chSysLockFromISR();
  chBSemSignalI(&irq_sem);
  ing916RequestReschedule();
  chSysUnlockFromISR();
  ing916ForeignIsrLeave(foreign);
  return 0U;
}

static THD_WORKING_AREA(wa_waiter, 256);
static THD_FUNCTION(waiter_thread, arg) {

  (void)arg;
  chRegSetThreadName("waiter");
  if (chBSemWaitTimeout(&irq_sem, TIME_MS2I(100)) == MSG_OK) {
    woken_at = cycles();
    woken = true;
  }
}

static bool test_irq_preemption(ing916_isr_t isr, uint32_t *latency) {
  thread_t *tp;
  uint32_t t0;
  int n;
  bool ok;

  chBSemObjectInit(&irq_sem, true);
  woken = false;
  ing916IrqRegister(TEST_IRQ, isr, NULL);
  n = ing916IrqNumber(TEST_IRQ);
  if (n < 0) {
    return false;
  }

  /* Higher priority than main: it must run as soon as the IRQ returns.*/
  tp = chThdCreateStatic(wa_waiter, sizeof wa_waiter, NORMALPRIO + 2,
                         waiter_thread, NULL);
  t0 = cycles();
  NVIC_SetPendingIRQ((IRQn_Type)n);
  __DSB();
  __ISB();
  /* No blocking call between the pend and this check: the waiter can only
     have run if the interrupt exit switched to it.*/
  ok = woken;
  chThdWait(tp);
  ing916IrqUnregister(TEST_IRQ);
  if (latency != NULL) {
    *latency = woken_at - t0;
  }
  return ok;
}

/*===========================================================================*/
/* Test 7: virtual timer.                                                    */
/*===========================================================================*/

static virtual_timer_t vt;
static volatile uint32_t vt_fired_at;

static void vt_cb(virtual_timer_t *vtp, void *p) {

  (void)vtp;
  (void)p;
  vt_fired_at = cycles();
}

/*===========================================================================*/
/* Main.                                                                     */
/*===========================================================================*/

static void finish(uint32_t failed_test) {

  selftest_result.failed_test = failed_test;
  chBSemSignal(&tests_done);
  chThdSleepMilliseconds(failed_test == 0U ? PASS_DELAY_MS : FAIL_DELAY_MS);
  ing916JumpToBootloader();
}

int main(void) {
  uint32_t hclk, t0, t1;
  systime_t s0;
  void *p;

  halInit();
  chSysInit();

  selftest_result.magic = 0x53454C46U;
  selftest_result.failed_test = 0xFFFFFFFFU;
  hclk = ing916GetHClk();
  selftest_result.hclk = hclk;

  /* Test 1: the system tick runs. Timed with the core cycle counter, which
     does not depend on the tick, so a dead tick cannot hang here.*/
  s0 = chVTGetSystemTimeX();
  t0 = cycles();
  while (chVTGetSystemTimeX() == s0) {
    if ((cycles() - t0) > hclk / 10U) {     /* 100 ms.*/
      ing916JumpToBootloader();             /* Immediate: same as a crash.*/
    }
  }

  chBSemObjectInit(&tests_done, true);
  (void)chThdCreateStatic(wa_guard, sizeof wa_guard, HIGHPRIO, guard_thread, NULL);

  /* Test 2: the tick rate matches the core clock (32768 Hz reference).*/
  chThdSleep(1);
  t0 = cycles();
  chThdSleepMilliseconds(500);
  t1 = cycles();
  selftest_result.tick_cycles = t1 - t0;
  if (!within_percent(t1 - t0, hclk / 2U, 3U)) {
    finish(2U);
  }

  /* Test 3: context switches and semaphores.*/
  if (!test_pingpong()) {
    finish(3U);
  }

  /* Test 4: ChibiOS ISR through a platform IRQ callback.*/
  if (!test_irq_preemption(test_isr, (uint32_t *)&selftest_result.irq_latency)) {
    finish(4U);
  }

  /* Test 5: reschedule request from a foreign handler.*/
  if (!test_irq_preemption(foreign_isr, NULL)) {
    finish(5U);
  }

  /* Test 6: heap.*/
  p = chHeapAlloc(NULL, 1024U);
  if (p == NULL) {
    finish(6U);
  }
  chHeapFree(p);

  /* Test 7: a virtual timer fires on time.*/
  chVTObjectInit(&vt);
  vt_fired_at = 0U;
  chThdSleep(1);
  t0 = cycles();
  chVTSet(&vt, TIME_MS2I(100), vt_cb, NULL);
  chThdSleepMilliseconds(150);
  if ((vt_fired_at == 0U) ||
      !within_percent(vt_fired_at - t0, hclk / 10U, 5U)) {
    finish(7U);
  }

  finish(0U);
  return 0;
}
