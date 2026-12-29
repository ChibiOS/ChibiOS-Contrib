/*
    ChibiOS - Copyright (C) 2026 Fabien Poussin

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
#include "rt_test_root.h"
#include "oslib_test_root.h"

/*
 * Interrupts test settings, the software settable flag 0 is used.
 */
#define IRQ_TEST_COUNT      100U
#define IRQ_TEST_PRIORITY   8U

/*
 * Demo status, meant to be inspected using a debugger. The demo does not need
 * any external connection.
 */
typedef enum {
  DEMO_STARTED = 1,
  DEMO_TESTING = 2,
  DEMO_PASSED  = 3,
  DEMO_FAILED  = 4
} demostate_t;

volatile demostate_t demo_state;

/* System clock frequency.*/
volatile uint32_t demo_sysclk;

/* Seconds counter, it can be compared with a clock.*/
volatile uint32_t demo_seconds;

/* Number of software interrupts served, IRQ_TEST_COUNT is expected.*/
volatile uint32_t demo_irqs;

/* Test suites report, zero terminated text.*/
char demo_log[20480];

/*
 * Test suites output function.
 */
static int log_putchar(int c) {
  static size_t n = 0;

  if (n < sizeof (demo_log) - 1U) {
    demo_log[n++] = (char)c;
  }

  return c;
}

/*
 * Software settable flag 0 interrupt.
 */
static BSEMAPHORE_DECL(irq_sem, true);

OSAL_IRQ_HANDLER(vector0) {

  OSAL_IRQ_PROLOGUE();

  INTC_SSCIR(0) = INTC_SSCIR_CLR;
  demo_irqs++;

  chSysLockFromISR();
  chBSemSignalI(&irq_sem);
  chSysUnlockFromISR();

  OSAL_IRQ_EPILOGUE();
}

/*
 * Interrupts test, each interrupt has to wake up this thread.
 */
static bool irq_test(void) {
  unsigned i;

  INTC_PSR(0) = INTC_PSR_ENABLE(INTC_PSR_CORE0, IRQ_TEST_PRIORITY);
  for (i = 0U; i < IRQ_TEST_COUNT; i++) {
    INTC_SSCIR(0) = INTC_SSCIR_SET;
    if (chBSemWaitTimeout(&irq_sem, TIME_MS2I(10)) != MSG_OK) {
      break;
    }
  }
  INTC_PSR(0) = 0U;

  return demo_irqs != IRQ_TEST_COUNT;
}

/*
 * Seconds counter and optional LED.
 */
static THD_WORKING_AREA(waThread1, 128);
static THD_FUNCTION(Thread1, arg) {
  systime_t time = chVTGetSystemTimeX();

  (void)arg;
  chRegSetThreadName("blinker");

#if defined(LINE_LED)
  palSetLineMode(LINE_LED, PAL_MODE_OUTPUT_PUSHPULL);
#endif

  while (true) {
#if defined(LINE_LED)
    palToggleLine(LINE_LED);
#endif
    time = chThdSleepUntilWindowed(time, chTimeAddX(time, TIME_S2I(1)));
    demo_seconds++;
  }
}

/*
 * Application entry point.
 */
int main(void) {
  bool failed;

  /*
   * System initializations.
   * - HAL initialization, this also initializes the configured device drivers
   *   and performs the board-specific initializations.
   * - Kernel initialization, the main() function becomes a thread and the
   *   RTOS is active.
   */
  halInit();
  chSysInit();

  demo_sysclk = halSPCGetSystemClock();
  demo_state = DEMO_STARTED;

  /*
   * Creates the blinker thread.
   */
  chThdCreateStatic(waThread1, sizeof (waThread1), NORMALPRIO + 10,
                    Thread1, NULL);

  /*
   * Interrupts test and test suites execution.
   */
  demo_state = DEMO_TESTING;
  failed  = demo_sysclk != SPC5_FMPLL0_SYSCLK;
  failed |= irq_test();
  failed |= test_execute_putchar(log_putchar, &rt_test_suite);
  failed |= test_execute_putchar(log_putchar, &oslib_test_suite);
  demo_state = failed ? DEMO_FAILED : DEMO_PASSED;

  /*
   * Normal main() thread activity, nothing to do.
   */
  while (true) {
    chThdSleepMilliseconds(500);
  }
}
