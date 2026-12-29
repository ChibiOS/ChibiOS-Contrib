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

/**
 * @file    ing916_power.h
 * @brief   The platform's power saving (sleep and deep sleep) under ChibiOS.
 */

#ifndef ING916_POWER_H
#define ING916_POWER_H

#include <stdbool.h>
#include <stdint.h>

/**
 * @brief   Shortest idle period handed to the platform, in system ticks.
 * @details Shorter waits are left to the idle thread's own WFI. The SDK's
 *          no-OS driver and the stock GMK68 firmware use 5.
 */
#if !defined(ING916_POWER_MIN_TICKS) || defined(__DOXYGEN__)
#define ING916_POWER_MIN_TICKS              5U
#endif

/**
 * @name    Trace points
 * @details For debugging: define ING916_POWER_TRACE(point, value) (in
 *          chconf.h, say) to record them. It is called with interrupts
 *          masked, inside the platform's sleep procedure for some points:
 *          no OS call, no platform call.
 * @{
 */
#define ING916_POWER_TP_SUPPRESS            1U  /**< value: ticks asked.  */
#define ING916_POWER_TP_PLANNED             2U  /**< value: ticks given.  */
#define ING916_POWER_TP_PRE_SLEEP           3U  /**< value: ticks.        */
#define ING916_POWER_TP_QUERY               4U
#define ING916_POWER_TP_ALLOWED             5U
#define ING916_POWER_TP_POST_SLEEP          6U
#define ING916_POWER_TP_WAKEUP              7U  /**< value: reason, mode. */
#define ING916_POWER_TP_RESTORED            8U
#define ING916_POWER_TP_AWAKE               9U
#define ING916_POWER_TP_RESUMED             10U /**< value: ticks slept.  */
/** @} */

/**
 * @brief   What the application does around a deep sleep.
 * @note    Both run with interrupts masked, inside the platform's sleep
 *          procedure, and must be short: no platform call and no flash
 *          write (one hung the chip), and no OS function but I-class ones
 *          in @p wakeup.
 */
typedef struct {
  /**
   * @brief   Before each deep sleep.
   * @details Returns true to allow it, after setting up the wake-up sources
   *          (GIO_EnableDeepSleepWakeupSource()); false keeps the chip in a
   *          plain sleep (WFI) this time. The platform's sleep timer needs
   *          the BLE controller (ing916BleStart()): without it, nothing but
   *          a wake-up source ends a deep sleep. Deep sleep powers down the
   *          peripherals: HAL drivers other than PAL and ST that are running
   *          must be stopped first, or restarted in @p wakeup.
   *          NULL: deep sleep is never allowed.
   */
  bool (*prepare)(void);
  /**
   * @brief   After a deep sleep that @p prepare allowed.
   * @details @p slept is false when the platform gave it up before powering
   *          anything down. When true, the port has already restored the
   *          clock gates, the pin configuration (PAL) and its interrupts;
   *          the system time is corrected after this returns. The kernel
   *          is locked: I-class functions may be called (a semaphore that
   *          wakes a thread, say); the idle thread reschedules after. May
   *          be NULL.
   */
  void (*wakeup)(bool slept);
} ing916_power_config_t;

/**
 * @brief   Counters, for tests.
 */
typedef struct {
  uint32_t idles;           /**< Idle hook runs with power saving on.     */
  uint32_t short_waits;     /**< Next timer closer than the minimum.      */
  uint32_t refused;         /**< Platform gave fewer than the minimum.    */
  uint32_t sleeps;          /**< Periods handed to the platform.          */
  uint32_t expired;         /**< SysTick reached the end of the period.   */
  uint32_t overruns;        /**< Ticks lost: woken after the period.      */
  uint32_t st_ctrl;         /**< SysTick after the last sleep: CTRL,      */
  uint32_t st_load;         /**< LOAD,                                    */
  uint32_t st_val;          /**< VAL.                                     */
  uint32_t cali;            /**< RT clock calibration used (us * 65536).  */
  uint32_t queries;         /**< Deep sleep queries from the platform.    */
  uint32_t allowed;         /**< Deep sleeps the application allowed.     */
  uint32_t deep_sleeps;     /**< Wake-ups after a deep sleep.             */
  uint32_t aborted;         /**< Deep sleeps the platform gave up.        */
  uint32_t irqs_lost;       /**< Sleeps after which IRQs were disabled.   */
  uint32_t core_lost;       /**< Sleeps that changed core settings.       */
  uint32_t core_changed;    /**< Which: SHP[n] bit n, CPACR 12, FPCCR 13. */
  uint64_t irqs_lost_mask;  /**< Which IRQs, by platform type.            */
  uint32_t max_ticks;       /**< Longest period handed to the platform.   */
  uint64_t ticks_planned;   /**< Sum of the periods handed to it.         */
  uint64_t ticks_slept;     /**< Ticks added to the system time.          */
  uint64_t us_slept;        /**< Platform time (us) across the sleeps.    */
  uint64_t wake_gpio;       /**< Last deep sleep wake-up: GPIO bits.      */
  uint32_t wake_other;      /**< Last deep sleep wake-up: other sources.  */
  uint32_t cgu_changed;     /**< CguCfg words a deep sleep changed (bits).*/
  uint32_t hclk_before;     /**< AHB clock before the last deep sleep.    */
  uint32_t hclk_after;      /**< AHB clock after it.                      */
} ing916_power_stats_t;

#ifdef __cplusplus
extern "C" {
#endif
  void ing916PowerStart(const ing916_power_config_t *config);
  void ing916PowerStop(void);
  void ing916PowerIdle(void);
  void ing916PowerGetStats(ing916_power_stats_t *stats, bool reset);
#ifdef __cplusplus
}
#endif

#endif /* ING916_POWER_H */
