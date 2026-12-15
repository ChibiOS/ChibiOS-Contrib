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
 * @file    ing916_gen_os.c
 * @brief   ChibiOS as the RTOS of the INGCHIPS platform (gen_os_driver_t).
 *
 * The platform binary runs on top of whatever OS the app hands it through a
 * gen_os_driver_t (see the SDK's port_gen_os_driver.h). With a "noos"
 * bundle such as noos_mini, which is what the GMK68 and P75 ship:
 *
 *  - the platform creates one task, the BLE host (GEN_TASK_PRIORITY_LOW);
 *    the link layer is not a task but is run by platform_controller_run(),
 *    which the host task reaches through queue_recv_msg();
 *  - timers are platform timers (platform_set_timer), whose callbacks run
 *    inside platform_controller_run(), i.e. in the host task.
 *
 * This driver follows the SDK's noos reference (examples/
 * peripheral_console_realtime/src/noos_impl.c) and the stock GMK68 firmware
 * for those parts, and maps the rest onto ChibiOS:
 *
 *  - os_start enters ChibiOS (crt0_ing916.S), which calls main();
 *  - the host task becomes a ChibiOS thread, started by ing916BleStart();
 *  - the queue receive blocks on a semaphore with a 1-tick timeout instead
 *    of spinning, so lower-priority threads (QMK) get the CPU;
 *  - SysTick and PendSV, which the platform forwards, go to ChibiOS.
 *
 * Status: everything up to main() and the ChibiOS kernel is exercised by
 * the self-test demo. The BLE host thread (ing916BleStart) runs on the
 * GMK68 with QMK: its Bluetooth LE keyboard, and its 2.4 GHz mode, which
 * switches the radio through it.
 */

#include <string.h>

#include "ch.h"
#include "hal.h"
#include "platform_api.h"
/* SDK header, unmodified: one of its declarations is not a prototype.*/
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wstrict-prototypes"
#include "port_gen_os_driver.h"
#pragma GCC diagnostic pop
#include "ing916_gen_os.h"

/*===========================================================================*/
/* Local definitions.                                                        */
/*===========================================================================*/

#define SW_TIMER_NUMBER                 8U

/* Platform timers count in 625 us units.*/
#define MS_TO_625US(ms)                 ((uint32_t)(((uint64_t)(ms) * 8U) / 5U))

/*===========================================================================*/
/* Local variables and types.                                                */
/*===========================================================================*/

typedef void (*f_task_entry)(void *);
typedef void (*f_timer_cb)(void *);

/* Critical sections (gen_os enter/leave_critical).*/
static uint32_t crit_saved_primask;
static uint32_t crit_nesting;

/* Platform allocations made before the kernel exists.*/
static uint8_t early_arena[ING916_GEN_OS_EARLY_ARENA_SIZE]
               __attribute__((aligned(8)));
static size_t early_used;

/* The BLE host task, recorded by task_create.*/
static f_task_entry host_entry;
static void *host_param;
static thread_t *host_thread;
static uint32_t handle_cnt;

/* Longest idle wait of the host thread (ing916BleSetIdleTicks()).*/
static volatile sysinterval_t host_idle_ticks = (sysinterval_t)ING916_BLE_HOST_IDLE_TICKS;

/* Counters, and the queue the host thread is waiting on (event_set wakes
   it, so that the controller runs).*/
static ing916_ble_host_stats_t host_stats;
static struct gen_queue *waiting_queue;

/*===========================================================================*/
/* Calls from interrupt handlers that are not ChibiOS ISRs.                  */
/*===========================================================================*/

/**
 * @brief   Marks the start of kernel use from a foreign interrupt handler.
 * @details The platform's own handlers, and app handlers without
 *          OSAL_IRQ_PROLOGUE(), run in an interrupt that ChibiOS does not
 *          know about. With CH_DBG_SYSTEM_STATE_CHECK the kernel would
 *          halt on their I-class calls, so the ISR state is entered here
 *          when needed. Does nothing in thread context or inside a ChibiOS
 *          ISR.
 *
 * @return  token for ing916ForeignIsrLeave().
 */
bool ing916ForeignIsrEnter(void) {

#if CH_DBG_SYSTEM_STATE_CHECK == TRUE
  if (port_is_isr_context() && (currcore->dbg.isr_cnt == (cnt_t)0)) {
    __dbg_check_enter_isr();
    return true;
  }
#endif
  return false;
}

/**
 * @brief   Marks the end of kernel use from a foreign interrupt handler.
 *
 * @param[in] entered   token from ing916ForeignIsrEnter()
 */
void ing916ForeignIsrLeave(bool entered) {

#if CH_DBG_SYSTEM_STATE_CHECK == TRUE
  if (entered) {
    __dbg_check_leave_isr();
  }
#else
  (void)entered;
#endif
}

/*===========================================================================*/
/* Memory.                                                                   */
/*===========================================================================*/

static bool kernel_running(void) {

  return ch_system.state == ch_sys_running;
}

static bool in_early_arena(const void *p) {

  return ((const uint8_t *)p >= early_arena) &&
         ((const uint8_t *)p < early_arena + sizeof early_arena);
}

static void *gen_malloc(uint32_t size) {
  void *p;

  if (!kernel_running()) {
    size_t n = ((size_t)size + 7U) & ~(size_t)7U;
    if (early_used + n > sizeof early_arena) {
      platform_raise_assertion(__FILE__, __LINE__);
      return NULL;
    }
    p = &early_arena[early_used];
    early_used += n;
    return p;
  }

  p = chHeapAlloc(NULL, (size_t)size);
  if (p == NULL) {
    platform_raise_assertion(__FILE__, __LINE__);
  }
  return p;
}

static void gen_free(void *p) {

  if ((p == NULL) || in_early_arena(p)) {
    /* Early allocations live forever.*/
    return;
  }
  chHeapFree(p);
}

/*===========================================================================*/
/* Critical sections.                                                        */
/*===========================================================================*/

/* Nestable, usable from threads and from interrupts, and from inside a
   ChibiOS lock (with CORTEX_SIMPLIFIED_PRIORITY the kernel lock is PRIMASK
   too, so restoring the saved state never unlocks a kernel lock).*/
static void gen_enter_critical(void) {
  uint32_t primask = __get_PRIMASK();

  __disable_irq();
  if (crit_nesting == 0U) {
    crit_saved_primask = primask;
  }
  crit_nesting++;
}

static void gen_leave_critical(void) {

  if (crit_nesting == 0U) {
    platform_raise_assertion(__FILE__, __LINE__);
    return;
  }
  crit_nesting--;
  if (crit_nesting == 0U) {
    __set_PRIMASK(crit_saved_primask);
  }
}

/*===========================================================================*/
/* Timers: platform timers, as in the SDK's noos driver.                     */
/*===========================================================================*/

typedef void (*f_plt_timer)(void);

struct sw_timer {
  f_plt_timer       plt_cb;
  f_timer_cb        cb;
  void             *user_data;
  uint32_t          timeout_625us;
  bool              used;
};

static void timer_dispatch(unsigned id);

#define DEF_SW_TIMER(id)                                                    \
  static void sw_timer_cb_##id(void) { timer_dispatch(id); }

DEF_SW_TIMER(0)
DEF_SW_TIMER(1)
DEF_SW_TIMER(2)
DEF_SW_TIMER(3)
DEF_SW_TIMER(4)
DEF_SW_TIMER(5)
DEF_SW_TIMER(6)
DEF_SW_TIMER(7)

static struct sw_timer sw_timers[SW_TIMER_NUMBER] = {
  { .plt_cb = sw_timer_cb_0 }, { .plt_cb = sw_timer_cb_1 },
  { .plt_cb = sw_timer_cb_2 }, { .plt_cb = sw_timer_cb_3 },
  { .plt_cb = sw_timer_cb_4 }, { .plt_cb = sw_timer_cb_5 },
  { .plt_cb = sw_timer_cb_6 }, { .plt_cb = sw_timer_cb_7 },
};

static void timer_dispatch(unsigned id) {

  if ((id < SW_TIMER_NUMBER) && sw_timers[id].used) {
    sw_timers[id].cb(sw_timers[id].user_data);
  }
}

static gen_handle_t gen_timer_create(uint32_t timeout_in_ms, void *user_data,
                                     void (*timer_cb)(void *)) {
  unsigned id;

  for (id = 0U; id < SW_TIMER_NUMBER; id++) {
    if (!sw_timers[id].used) {
      break;
    }
  }
  if (id >= SW_TIMER_NUMBER) {
    platform_raise_assertion(__FILE__, __LINE__);
    return (gen_handle_t)0;
  }

  sw_timers[id].cb            = timer_cb;
  sw_timers[id].user_data     = user_data;
  sw_timers[id].timeout_625us = MS_TO_625US(timeout_in_ms);
  sw_timers[id].used          = true;
  return (gen_handle_t)&sw_timers[id];
}

static void gen_timer_start(gen_handle_t timer) {
  struct sw_timer *p = (struct sw_timer *)timer;

  platform_set_timer(p->plt_cb, p->timeout_625us);
}

static void gen_timer_stop(gen_handle_t timer) {
  struct sw_timer *p = (struct sw_timer *)timer;

  platform_set_timer(p->plt_cb, 0U);
}

static void gen_timer_delete(gen_handle_t timer) {
  struct sw_timer *p = (struct sw_timer *)timer;

  platform_set_timer(p->plt_cb, 0U);
  p->used = false;
}

/*===========================================================================*/
/* Tasks.                                                                    */
/*===========================================================================*/

static gen_handle_t gen_task_create(const char *name, void (*entry)(void *),
                                    void *parameter, uint32_t stack_size,
                                    enum gen_os_task_priority priority) {

  (void)name;
  (void)stack_size;

  /* As in the SDK's noos driver: only the host task is run, the controller
     is driven by platform_controller_run() from queue_recv_msg().*/
  if (priority == GEN_TASK_PRIORITY_LOW) {
    host_entry = entry;
    host_param = parameter;
  }
  return (gen_handle_t)(uintptr_t)(++handle_cnt);
}

/*===========================================================================*/
/* Kernel locks from platform calls.                                         */
/*===========================================================================*/

/* The platform calls into the kernel from inside its own critical sections
   (gen_enter_critical(): PRIMASK set), e.g. queue_send_msg from the host
   task. With CORTEX_SIMPLIFIED_PRIORITY the kernel lock is PRIMASK too, so
   chSysGetStatusAndLockX() takes no lock there: the state checker halts on
   the I-class call that follows (SV#10), and a reschedule would switch
   threads inside the platform's critical section. gen_lock() records the
   lock for the state checker in that case, and the callers then defer the
   reschedule to the reschedule interrupt, which runs once the platform
   unmasks interrupts.*/
typedef struct {
  syssts_t          sts;
  bool              masked;     /* interrupts were already masked */
  bool              dbg_locked; /* lock recorded for the state checker */
} gen_lock_t;

static void gen_lock(gen_lock_t *l) {

  l->sts = chSysGetStatusAndLockX();
  l->masked = port_is_locked(l->sts);
  l->dbg_locked = false;
#if CH_DBG_SYSTEM_STATE_CHECK == TRUE
  if (l->masked && (currcore->dbg.lock_cnt == (cnt_t)0)) {
    if (port_is_isr_context()) {
      __dbg_check_lock_from_isr();
    }
    else {
      __dbg_check_lock();
    }
    l->dbg_locked = true;
  }
#endif
}

static void gen_unlock(const gen_lock_t *l) {

#if CH_DBG_SYSTEM_STATE_CHECK == TRUE
  if (l->dbg_locked) {
    if (port_is_isr_context()) {
      __dbg_check_unlock_from_isr();
    }
    else {
      __dbg_check_unlock();
    }
  }
#endif
  chSysRestoreStatusX(l->sts);
}

/* After an I-class wake-up, inside gen_lock().*/
static void gen_reschedule(const gen_lock_t *l) {

  if (port_is_isr_context() || l->masked) {
    ing916RequestReschedule();
  }
  else {
    chSchRescheduleS();
  }
}

/*===========================================================================*/
/* Queues.                                                                   */
/*===========================================================================*/

struct gen_queue {
  int               len;
  int               item_size;
  int               count;
  int               head;
  binary_semaphore_t data_ready;
  uint8_t           data[];
};

static gen_handle_t gen_queue_create(int len, int item_size) {
  struct gen_queue *q;

  q = gen_malloc((uint32_t)(sizeof (struct gen_queue) +
                            (size_t)len * (size_t)item_size));
  if (q == NULL) {
    return (gen_handle_t)0;
  }
  q->len       = len;
  q->item_size = item_size;
  q->count     = 0;
  q->head      = 0;
  chBSemObjectInit(&q->data_ready, true);
  host_stats.queues_created++;
  return (gen_handle_t)q;
}

/* Never blocks; may be called from interrupts (platform handlers).*/
static int gen_queue_send_msg(gen_handle_t queue, void *msg) {
  struct gen_queue *q = (struct gen_queue *)queue;
  gen_lock_t l;
  bool foreign;
  int r = -1;

  foreign = kernel_running() && ing916ForeignIsrEnter();
  gen_lock(&l);
  if (q->count < q->len) {
    int tail = (q->head + q->count) % q->len;
    memcpy(&q->data[(size_t)tail * (size_t)q->item_size], msg,
           (size_t)q->item_size);
    q->count++;
    host_stats.queue_sends++;
    if (port_is_isr_context()) {
      host_stats.queue_sends_isr++;
    }
    if (kernel_running()) {
      chBSemSignalI(&q->data_ready);
      gen_reschedule(&l);
    }
    r = 0;
  }
  gen_unlock(&l);
  ing916ForeignIsrLeave(foreign);
  return r;
}

/* Returns 0 with a message, non-zero otherwise. Runs the link layer first,
   as the noos driver does, then waits for a message, a platform event or
   host_idle_ticks (ING916_BLE_HOST_IDLE_TICKS at start, default 1: the
   controller is polled every tick while idle).*/
static int gen_queue_recv_msg(gen_handle_t queue, void *msg) {
  struct gen_queue *q = (struct gen_queue *)queue;
  int r = -1;

  platform_controller_run();

  chSysLock();
  host_stats.runs++;
  if (q->count == 0) {
    host_stats.waits++;
    waiting_queue = q;
    if (chBSemWaitTimeoutS(&q->data_ready,
                           host_idle_ticks) == MSG_TIMEOUT) {
      host_stats.wake_timeouts++;
    }
    waiting_queue = NULL;
  }
  if (q->count > 0) {
    memcpy(msg, &q->data[(size_t)q->head * (size_t)q->item_size],
           (size_t)q->item_size);
    q->head = (q->head + 1) % q->len;
    q->count--;
    r = 0;
  }
  chSysUnlock();
  return r;
}

/*===========================================================================*/
/* Events.                                                                   */
/*===========================================================================*/

static gen_handle_t gen_event_create(void) {
  binary_semaphore_t *bs = gen_malloc(sizeof (binary_semaphore_t));

  if (bs != NULL) {
    chBSemObjectInit(bs, true);
  }
  host_stats.events_created++;
  return (gen_handle_t)bs;
}

static int gen_event_wait(gen_handle_t event) {

  return chBSemWait((binary_semaphore_t *)event) == MSG_OK ? 0 : 1;
}

static void gen_event_set(gen_handle_t event) {
  gen_lock_t l;
  bool foreign;

  if (!kernel_running()) {
    return;
  }
  foreign = ing916ForeignIsrEnter();
  gen_lock(&l);
  host_stats.event_sets++;
  if (port_is_isr_context()) {
    host_stats.event_sets_isr++;
  }
  chBSemSignalI((binary_semaphore_t *)event);
  /* With a noos bundle the controller runs in the host thread: an event
     for it (from the radio, say) must wake that thread.*/
  if (waiting_queue != NULL) {
    chBSemSignalI(&waiting_queue->data_ready);
  }
  gen_reschedule(&l);
  gen_unlock(&l);
  ing916ForeignIsrLeave(foreign);
}

/*===========================================================================*/
/* Exceptions forwarded by the platform.                                     */
/*===========================================================================*/

extern void _ing916_os_start(void);
extern void PendSV_Handler(void);       /* ARMv7-M port, chcore.c.*/

#if CORTEX_SIMPLIFIED_PRIORITY == FALSE
#error "ing916_gen_os needs CORTEX_SIMPLIFIED_PRIORITY == TRUE (PRIMASK locking, PendSV switching)"
#endif

/* ChibiOS does not use SVC with CORTEX_SIMPLIFIED_PRIORITY.*/
static void gen_svc_isr(void) {

  chSysHalt("SVC");
}

static void gen_tick_isr(void) {

#if OSAL_ST_MODE != OSAL_ST_MODE_NONE
  /* SysTick only runs once halInit() has started it.*/
  ing916_st_tick_isr();
#endif
}

/*===========================================================================*/
/* The driver.                                                               */
/*===========================================================================*/

static const gen_os_driver_t gen_os_driver = {
  .timer_create   = gen_timer_create,
  .timer_start    = gen_timer_start,
  .timer_stop     = gen_timer_stop,
  .timer_delete   = gen_timer_delete,

  .task_create    = gen_task_create,

  .queue_create   = gen_queue_create,
  .queue_send_msg = gen_queue_send_msg,
  .queue_recv_msg = gen_queue_recv_msg,

  .event_create   = gen_event_create,
  .event_set      = gen_event_set,
  .event_wait     = gen_event_wait,

  .malloc         = gen_malloc,
  .free           = gen_free,
  .enter_critical = gen_enter_critical,
  .leave_critical = gen_leave_critical,

  .os_start       = _ing916_os_start,
  .tick_isr       = gen_tick_isr,
  .svc_isr        = gen_svc_isr,
  .pendsv_isr     = PendSV_Handler,
};

/*===========================================================================*/
/* BLE host thread.                                                          */
/*===========================================================================*/

static THD_FUNCTION(ble_host_thread, arg) {

  (void)arg;
  chRegSetThreadName("ble_host");
  platform_init_controller();
  host_entry(host_param);       /* Never returns.*/
}

/**
 * @brief   Changes the longest idle wait of the BLE host thread.
 * @details See @p ING916_BLE_HOST_IDLE_TICKS, the value at start. A longer
 *          wait lets the chip sleep longer while the radio is quiet (the
 *          platform's power saving, ing916_power.c); it takes effect from
 *          the host thread's next wait.
 *
 * @param[in] ticks     system ticks, TIME_INFINITE to wait only for messages
 *                      and platform events
 *
 * @api
 */
void ing916BleSetIdleTicks(sysinterval_t ticks) {

  host_idle_ticks = ticks;
}

/**
 * @brief   Counters of the BLE host thread's waits, for tuning
 *          ING916_BLE_HOST_IDLE_TICKS.
 *
 * @api
 */
const ing916_ble_host_stats_t *ing916BleHostStats(void) {

  return &host_stats;
}

/**
 * @brief   Starts the platform's BLE host task as a ChibiOS thread.
 * @note    Register PLATFORM_CB_EVT_PROFILE_INIT and any kv backend before:
 *          the host calls them as it starts.
 *
 * @return  false if the platform did not create a host task.
 * @api
 */
bool ing916BleStart(void) {

  if ((host_entry == NULL) || (host_thread != NULL)) {
    return false;
  }
  host_thread = chThdCreateFromHeap(NULL,
                                    THD_WORKING_AREA_SIZE(ING916_BLE_THREAD_STACK_SIZE),
                                    "ble_host", ING916_BLE_THREAD_PRIO,
                                    ble_host_thread, NULL);
  return host_thread != NULL;
}

/*===========================================================================*/
/* App entry.                                                                */
/*===========================================================================*/

__attribute__((weak))
void ing916_app_init(void) {

}

/**
 * @brief   Called by Reset_Handler on the platform's stack.
 *
 * @return  the gen_os_driver_t for the platform.
 */
const void *ing916_app_entry(void) {

  ing916_app_init();
  return &gen_os_driver;
}
