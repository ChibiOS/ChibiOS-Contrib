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
 * @file    ing916_gen_os.h
 * @brief   ChibiOS as the RTOS of the INGCHIPS platform (gen_os_driver_t).
 */

#ifndef ING916_GEN_OS_H
#define ING916_GEN_OS_H

/**
 * @brief   Size of the arena used for platform allocations made before
 *          the kernel starts (gen_os malloc, queues, events).
 * @note    The GMK68's platform uses 2496 bytes (measured over SWD), most
 *          of it a 64 x 32 byte message queue. Running out raises a
 *          platform assertion in gen_malloc() before the app starts.
 */
#if !defined(ING916_GEN_OS_EARLY_ARENA_SIZE) || defined(__DOXYGEN__)
#define ING916_GEN_OS_EARLY_ARENA_SIZE      4096U
#endif

/**
 * @brief   Stack size of the BLE host thread.
 */
#if !defined(ING916_BLE_THREAD_STACK_SIZE) || defined(__DOXYGEN__)
#define ING916_BLE_THREAD_STACK_SIZE        2048U
#endif

/**
 * @brief   Priority of the BLE host thread.
 */
#if !defined(ING916_BLE_THREAD_PRIO) || defined(__DOXYGEN__)
#define ING916_BLE_THREAD_PRIO              (NORMALPRIO + 2)
#endif

/**
 * @brief   Longest wait of the idle BLE host thread, in system ticks.
 * @details The host thread runs the platform's controller, then waits for
 *          a message for the host, a platform event (gen_os event_set), or
 *          this many ticks, whichever comes first. With 1 the controller is
 *          polled every tick while idle (the safe default). Longer waits
 *          save power only if the platform signals everything the
 *          controller has to do; ing916BleHostStats() shows whether it
 *          does (event_sets_isr counts its signals from interrupts).
 *          ing916BleSetIdleTicks() changes it at run time.
 */
#if !defined(ING916_BLE_HOST_IDLE_TICKS) || defined(__DOXYGEN__)
#define ING916_BLE_HOST_IDLE_TICKS          1U
#endif

/**
 * @brief   Counters of the BLE host thread's waits (ing916BleHostStats()).
 */
typedef struct {
  uint32_t  runs;               /**< Controller runs (queue receives).     */
  uint32_t  waits;              /**< Waits for a message or event.         */
  uint32_t  wake_timeouts;      /**< Waits that ended by timeout.          */
  uint32_t  queue_sends;        /**< Messages sent to a queue.             */
  uint32_t  queue_sends_isr;    /**< ... from an interrupt.                */
  uint32_t  event_sets;         /**< gen_os event_set calls.               */
  uint32_t  event_sets_isr;     /**< ... from an interrupt.                */
  uint32_t  events_created;     /**< gen_os event_create calls.            */
  uint32_t  queues_created;     /**< gen_os queue_create calls.            */
} ing916_ble_host_stats_t;

#ifdef __cplusplus
extern "C" {
#endif
  /* Called by crt0_ing916.S, returns the gen_os_driver_t to the platform.*/
  const void *ing916_app_entry(void);
  /* Optional application hook, runs in ing916_app_entry() on the platform's
     stack, before the platform starts the OS. Default: does nothing.*/
  void ing916_app_init(void);
  /* Starts the platform's BLE host task as a ChibiOS thread.*/
  bool ing916BleStart(void);
  /* Counters of the BLE host thread's waits.*/
  const ing916_ble_host_stats_t *ing916BleHostStats(void);
  void ing916BleSetIdleTicks(sysinterval_t ticks);
  /* Kernel use from interrupt handlers that are not ChibiOS ISRs.*/
  bool ing916ForeignIsrEnter(void);
  void ing916ForeignIsrLeave(bool entered);
#ifdef __cplusplus
}
#endif

#endif /* ING916_GEN_OS_H */
