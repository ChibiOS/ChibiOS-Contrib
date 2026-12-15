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
 * @file    ing916_power.c
 * @brief   The platform's power saving (sleep and deep sleep) under ChibiOS.
 *
 * With PLATFORM_CFG_POWER_SAVING on, the platform puts the chip to sleep
 * when the OS hands it an idle period: the app calls
 * platform_pre_suppress_ticks_and_sleep_processing() with the ticks until
 * its next timer (the platform may shorten them, for the radio), then
 * platform_pre_sleep_processing() and platform_post_sleep_processing(),
 * which return after the sleep. Inside, the platform asks the app whether
 * deep sleep is allowed (PLATFORM_CB_EVT_QUERY_DEEP_SLEEP_ALLOWED); if not,
 * the chip only waits for an interrupt. A deep sleep powers the peripherals
 * down, and the platform calls PLATFORM_CB_EVT_ON_DEEP_SLEEP_WAKEUP after.
 *
 * This follows the SDK's RT-Thread and LiteOS ports (examples/
 * peripheral_console_rt-thread, examples-gcc/peripheral_console_liteos),
 * which reimplement FreeRTOS's tickless idle: the SysTick, which counts the
 * 32 kHz real-time clock, is reloaded with the whole idle period so that
 * it wakes the chip at its end, and the ticks that went by are added to the
 * system time afterwards. Unlike those ports, the time asleep is measured
 * with platform_get_us_time(), not with what the SysTick counted: the
 * platform's sleep procedure changes the SysTick (see
 * suppress_ticks_and_sleep()). Here:
 *
 *  - ing916PowerIdle() runs from the idle thread (CH_CFG_IDLE_LOOP_HOOK),
 *    with interrupts masked from the start of the period to the end of the
 *    correction, so no interrupt sees the system time half corrected;
 *  - ChibiOS runs in tick mode (CH_CFG_ST_TIMEDELTA == 0): the period never
 *    goes past the first virtual timer, so the correction only moves the
 *    system time and the first timer's delta, and a period that ran to the
 *    end leaves its last tick to the SysTick interrupt, which fires the
 *    timer as usual;
 *  - before a deep sleep the port saves the clock gates, the pins (PAL) and
 *    which of its IRQs are enabled, and turns on the GPIO retention, which
 *    holds the pins while the chip sleeps; after it, it puts them back. The
 *    application decides whether deep sleep is allowed and sets up its
 *    wake-up sources (ing916_power_config_t).
 */

#include <string.h>

#include "ch.h"
#include "hal.h"
#include "platform_api.h"
#include "peripheral_gpio.h"
#include "peripheral_sysctrl.h"
#include "ing916_power.h"

/* Needs tick mode: with CH_CFG_ST_TIMEDELTA > 0 nothing is built, and an
   app that uses it doesn't link.*/
#if CH_CFG_ST_TIMEDELTA == 0

/*===========================================================================*/
/* Local definitions.                                                        */
/*===========================================================================*/

/* Debug trace points, see ING916_POWER_TRACE in ing916_power.h.*/
#if !defined(ING916_POWER_TRACE)
#define ING916_POWER_TRACE(point, value)    do { } while (false)
#endif

/* SysTick counts per system tick.*/
#define CYCLES_PER_TICK     (ING916_SYSTICK_REF_HZ / CH_CFG_ST_FREQUENCY)

/* Longest period the 24-bit SysTick can count.*/
#define MAX_TICKS           (SysTick_LOAD_RELOAD_Msk / CYCLES_PER_TICK)

/*===========================================================================*/
/* Local variables.                                                          */
/*===========================================================================*/

static const ing916_power_config_t *volatile config;
static volatile bool enabled;
static bool callbacks_set;
static bool deep_pending;
static ing916_power_stats_t stats;

/* Saved before a deep sleep.*/
static struct {
  ing916_pins_t pins;
  uint32_t cgu[8];
} saved;

/*===========================================================================*/
/* Platform callbacks.                                                       */
/*===========================================================================*/

/* Inside platform_pre_sleep_processing(), interrupts masked.*/
static uint32_t cb_query(void *data, void *user_data) {
  const ing916_power_config_t *cfg = config;
  unsigned i;

  (void)data;
  (void)user_data;

  ING916_POWER_TRACE(ING916_POWER_TP_QUERY, 0U);
  stats.queries++;
  if ((cfg == NULL) || (cfg->prepare == NULL) || !cfg->prepare()) {
    return 0U;
  }
  for (i = 0U; i < 8U; i++) {
    saved.cgu[i] = APB_SYSCTRL->CguCfg[i];
  }
  ing916PinsSave(&saved.pins);
  stats.hclk_before = SYSCTRL_GetHClk();
  SYSCTRL_EnableWakeupSourceDetection();
  GIO_EnableRetentionGroupA(1U);
  GIO_EnableRetentionGroupB(1U);
  deep_pending = true;
  stats.allowed++;
  ING916_POWER_TRACE(ING916_POWER_TP_ALLOWED, 0U);
  return PLATFORM_ALLOW_DEEP_SLEEP;
}

/* Inside platform_post_sleep_processing(), interrupts masked.*/
static uint32_t cb_wakeup(void *data, void *user_data) {
  const platform_wakeup_call_info_t *info = data;
  const ing916_power_config_t *cfg = config;
  bool slept;
  unsigned i;

  (void)user_data;

  ING916_POWER_TRACE(ING916_POWER_TP_WAKEUP, ((uint32_t)info->reason << 8) | info->mode);
  if (!deep_pending) {
    return 0U;
  }
  deep_pending = false;
  slept = info->reason == (uint8_t)PLATFORM_WAKEUP_REASON_NORMAL;
  if (slept) {
    SYSCTRL_WakeupSource_t src;
    uint32_t changed = 0U;

    stats.deep_sleeps++;
    for (i = 0U; i < 8U; i++) {
      if (APB_SYSCTRL->CguCfg[i] != saved.cgu[i]) {
        changed |= 1U << i;
      }
    }
    stats.cgu_changed |= changed;
    stats.hclk_after = SYSCTRL_GetHClk();
    /* Clocks that were on (bits set in CguCfg 3 and 5) on again; none is
       turned off, the platform may need one it turned on. The boot loader
       sets the clock sources and dividers on wake-up
       (SYSCTRL_EnableConfigClocksAfterWakeup).*/
    APB_SYSCTRL->CguCfg[3] |= saved.cgu[3];
    APB_SYSCTRL->CguCfg[5] |= saved.cgu[5];
    /* Written while the retention holds the pins, effective when it ends.*/
    ing916PinsRestore(&saved.pins);
    if (SYSCTRL_GetLastWakeupSource(&src) != 0U) {
      stats.wake_gpio  = src.gpio;
      stats.wake_other = src.other;
    }
    else {
      stats.wake_gpio  = 0U;
      stats.wake_other = 0U;
    }
  }
  else {
    stats.aborted++;
  }
  GIO_EnableRetentionGroupB(0U);
  GIO_EnableRetentionGroupA(0U);
  if ((cfg != NULL) && (cfg->wakeup != NULL)) {
    cfg->wakeup(slept);
  }
  ING916_POWER_TRACE(ING916_POWER_TP_RESTORED, 0U);
  return 0U;
}

/*===========================================================================*/
/* Tickless idle.                                                            */
/*===========================================================================*/

/* Core settings ChibiOS depends on: exception priorities (PendSV must stay
   the lowest), FPU access and lazy stacking. The platform should keep them
   across a sleep, as the SDK's FreeRTOS ports rely on; checked anyway.*/
typedef struct {
  uint8_t  shp[12];
  uint32_t cpacr, fpccr;
} core_t;

static void core_save(core_t *c) {
  unsigned i;

  for (i = 0U; i < 12U; i++) {
    c->shp[i] = SCB->SHP[i];
  }
  c->cpacr = SCB->CPACR;
  c->fpccr = FPU->FPCCR;
}

/* Returns what had changed: bit n for SHP[n], bit 12 CPACR, bit 13 FPCCR.*/
static uint32_t core_restore(const core_t *c) {
  uint32_t changed = 0U;
  unsigned i;

  for (i = 0U; i < 12U; i++) {
    if (SCB->SHP[i] != c->shp[i]) {
      SCB->SHP[i] = c->shp[i];
      changed |= 1U << i;
    }
  }
  if (SCB->CPACR != c->cpacr) {
    SCB->CPACR = c->cpacr;
    changed |= 1U << 12;
  }
  if (FPU->FPCCR != c->fpccr) {
    FPU->FPCCR = c->fpccr;
    changed |= 1U << 13;
  }
  if (changed != 0U) {
    __DSB();
    __ISB();
  }
  return changed;
}

/* Waits for the SysTick's next count (a 32 kHz edge), for at most about
   100 us; returns the platform time then.*/
static uint64_t wait_edge(void) {
  uint32_t v = SysTick->VAL;
  uint64_t t = platform_get_us_time(), now;

  do {
    now = platform_get_us_time();
  } while ((SysTick->VAL == v) && ((now - t) < 100U));
  return now;
}

/* Sleeps for at most "ticks" system ticks and returns how many tick
   boundaries went by, at most ticks - 1: when the period ran to the end,
   the last one is left pending in the SysTick interrupt, which fires the
   first timer as usual. Interrupts masked.

   The time asleep is measured with the platform's clock
   (platform_get_us_time()): the platform's sleep procedure changes the
   SysTick, so what the SysTick counted can't be used, as the SDK's
   FreeRTOS-derived ports do (measured on the GMK68: with them the system
   time ran ten times too fast). The SysTick only wakes the chip at the end
   of the period. Both ends are taken right after a SysTick count, so that
   the SysTick restarts in step with the ticks it would have counted.*/
static uint32_t suppress_ticks_and_sleep(uint32_t ticks) {
  uint32_t left, cycles, done, rest, n, cali;
  bool pending;
  uint64_t t0, t1;

  /* Cycles left in the current tick, just after a count: the counter
     reaches 0 (the tick's end) in "left" more counts. A tick that ended
     before the interrupts were masked is pending and counted by its
     interrupt.*/
  t0 = wait_edge();
  SysTick->CTRL &= ~SysTick_CTRL_ENABLE_Msk;
  left = SysTick->VAL;
  pending = (SCB->ICSR & SCB_ICSR_PENDSTSET_Msk) != 0U;
  if (left == 0U) {
    left = CYCLES_PER_TICK;
  }

  /* Reloaded on the next count, then reaches 0 at the end of the period,
     waking the chip if nothing else does.*/
  SysTick->LOAD = left + (CYCLES_PER_TICK * (ticks - 1U)) - 1U;
  SysTick->VAL  = 0U;
  SysTick->CTRL |= SysTick_CTRL_ENABLE_Msk;

  ING916_POWER_TRACE(ING916_POWER_TP_PRE_SLEEP, ticks);
  platform_pre_sleep_processing();
  ING916_POWER_TRACE(ING916_POWER_TP_POST_SLEEP, 0U);
  platform_post_sleep_processing();
  ING916_POWER_TRACE(ING916_POWER_TP_AWAKE, 0U);

  t1 = wait_edge();
  SysTick->CTRL = SysTick_CTRL_TICKINT_Msk;
  stats.st_ctrl = SysTick->CTRL;
  stats.st_load = SysTick->LOAD;
  stats.st_val  = SysTick->VAL;
  if ((stats.st_ctrl & SysTick_CTRL_COUNTFLAG_Msk) != 0U) {
    stats.expired++;
  }
  /* Counted here, not by the interrupt.*/
  SCB->ICSR = SCB_ICSR_PENDSTCLR_Msk;

  /* Counts from t0 to t1, rounded, at the clock's calibrated rate: the
     calibration value is its period in us times 65536 (the SysTick counts
     the RC clock as it runs, about 32768 Hz after the start-up tune).*/
  cali = platform_read_info(PLATFORM_INFO_RT_CLK_CALI_VALUE);
  if ((cali < (65536000000U / (ING916_SYSTICK_REF_HZ + (ING916_SYSTICK_REF_HZ / 10U)))) ||
      (cali > (65536000000U / (ING916_SYSTICK_REF_HZ - (ING916_SYSTICK_REF_HZ / 10U))))) {
    /* Not plausible (more than 10 % off): nominal rate.*/
    cali = (uint32_t)(65536000000ULL / ING916_SYSTICK_REF_HZ);
  }
  stats.cali = cali;
  cycles = (uint32_t)((((t1 - t0) * 65536U) + (cali / 2U)) / cali);
  if (cycles < left) {
    done = 0U;
    rest = left - cycles;
  }
  else {
    done = 1U + ((cycles - left) / CYCLES_PER_TICK);
    rest = CYCLES_PER_TICK - ((cycles - left) % CYCLES_PER_TICK);
  }
  if (pending) {
    /* Not counted yet.*/
    SCB->ICSR = SCB_ICSR_PENDSTSET_Msk;
  }
  if (done >= ticks) {
    /* Ran to the end (or past it: the rest is lost, timers fire late).*/
    stats.overruns += done - ticks;
    done = ticks - 1U;
    rest = CYCLES_PER_TICK;
    SCB->ICSR = SCB_ICSR_PENDSTSET_Msk;
  }

  /* A boundary on the very next count can't be loaded (LOAD 0 counts
     nothing): counted now, or left to the interrupt at the period's end.*/
  if (rest < 2U) {
    if ((done + 1U) < ticks) {
      done++;
    }
    else {
      SCB->ICSR = SCB_ICSR_PENDSTSET_Msk;
    }
    rest += CYCLES_PER_TICK;
  }

  /* Restarted: reloaded on the next count, reaches 0 "rest" counts after
     t1; then whole ticks once that is loaded.*/
  SysTick->LOAD = rest - 1U;
  SysTick->VAL  = 0U;
  SysTick->CTRL = SysTick_CTRL_TICKINT_Msk | SysTick_CTRL_ENABLE_Msk;
  for (n = 0U; (SysTick->VAL == 0U) && (n < 100000U); n++) {
  }
  SysTick->LOAD = CYCLES_PER_TICK - 1U;

  return done;
}

/**
 * @brief   Hands the idle time to the platform's power saving.
 * @details Call from CH_CFG_IDLE_LOOP_HOOK(). Does nothing unless
 *          @p ing916PowerStart() was called.
 */
void ing916PowerIdle(void) {
  virtual_timers_list_t *vtlp = &currcore->vtlist;
  uint32_t ticks, planned, done;
  uint64_t irqs, lost, t0;
  uint32_t changed;
  core_t core;

  if (!enabled) {
    return;
  }

  chSysLock();
  if (!enabled) {
    chSysUnlock();
    return;
  }
  stats.idles++;

  /* Ticks until the first virtual timer fires.*/
  if (ch_dlist_notempty(&vtlp->dlist)) {
    ticks = (uint32_t)vtlp->dlist.next->delta;
  }
  else {
    ticks = MAX_TICKS;
  }
  if (ticks > MAX_TICKS) {
    ticks = MAX_TICKS;
  }
  if (ticks < ING916_POWER_MIN_TICKS) {
    stats.short_waits++;
    chSysUnlock();
    return;
  }

  ING916_POWER_TRACE(ING916_POWER_TP_SUPPRESS, ticks);
  planned = platform_pre_suppress_ticks_and_sleep_processing(ticks);
  ING916_POWER_TRACE(ING916_POWER_TP_PLANNED, planned);
  if (planned < ING916_POWER_MIN_TICKS) {
    stats.refused++;
    chSysUnlock();
    return;
  }
  if (planned > ticks) {
    planned = ticks;
  }

  irqs = ing916IrqGetEnabled();
  core_save(&core);
  t0 = platform_get_us_time();
  done = suppress_ticks_and_sleep(planned);
  stats.us_slept += platform_get_us_time() - t0;
  changed = core_restore(&core);
  if (changed != 0U) {
    stats.core_lost++;
    stats.core_changed |= changed;
  }
  lost = irqs & ~ing916IrqGetEnabled();
  if (lost != 0U) {
    stats.irqs_lost++;
    stats.irqs_lost_mask |= lost;
    ing916IrqEnable(lost);
  }

  /* System time and first timer moved by what went by; done is below
     the first timer's delta (see suppress_ticks_and_sleep()).*/
  if (done > 0U) {
    vtlp->systime += (systime_t)done;
    if (ch_dlist_notempty(&vtlp->dlist)) {
      chDbgAssert(vtlp->dlist.next->delta > (sysinterval_t)done,
                  "timer overrun");
      vtlp->dlist.next->delta -= (sysinterval_t)done;
    }
  }
  stats.sleeps++;
  stats.ticks_planned += planned;
  stats.ticks_slept += done;
  if (planned > stats.max_ticks) {
    stats.max_ticks = planned;
  }
  chSysUnlock();

  platform_os_idle_resumed_hook();
  ING916_POWER_TRACE(ING916_POWER_TP_RESUMED, done);

  /* A thread the wake-up callback made ready runs now, not at the next
     interrupt.*/
  chSysLock();
  chSchRescheduleS();
  chSysUnlock();
}

/*===========================================================================*/
/* Exported functions.                                                       */
/*===========================================================================*/

/**
 * @brief   Turns the platform's power saving on.
 * @details From here on the idle thread hands idle periods of at least
 *          @p ING916_POWER_MIN_TICKS to the platform, which sleeps until
 *          the next timer, the radio's next event or an interrupt.
 *
 * @param[in] cfg       deep sleep policy, NULL for plain sleep only
 */
void ing916PowerStart(const ing916_power_config_t *cfg) {

  if (!callbacks_set) {
    platform_set_evt_callback(PLATFORM_CB_EVT_QUERY_DEEP_SLEEP_ALLOWED,
                              cb_query, NULL);
    platform_set_evt_callback(PLATFORM_CB_EVT_ON_DEEP_SLEEP_WAKEUP,
                              cb_wakeup, NULL);
    callbacks_set = true;
  }
  config = cfg;
  platform_config(PLATFORM_CFG_POWER_SAVING, PLATFORM_CFG_ENABLE);
  enabled = true;
}

/**
 * @brief   Turns the platform's power saving off.
 */
void ing916PowerStop(void) {

  enabled = false;
  platform_config(PLATFORM_CFG_POWER_SAVING, PLATFORM_CFG_DISABLE);
  config = NULL;
}

/**
 * @brief   Copies the counters.
 *
 * @param[out] s        the counters
 * @param[in] reset     true to zero them after
 */
void ing916PowerGetStats(ing916_power_stats_t *s, bool reset) {

  chSysLock();
  *s = stats;
  if (reset) {
    memset(&stats, 0, sizeof stats);
  }
  chSysUnlock();
}

#endif /* CH_CFG_ST_TIMEDELTA == 0 */
