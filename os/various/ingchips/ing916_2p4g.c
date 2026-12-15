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
 * @file    ing916_2p4g.c
 * @brief   INGCHIPS proprietary 2.4 GHz mode, open driver (master side).
 * @details Written from ING916_2P4G.md, which has the registers,
 *          values and sequences; the section names below are its own.
 *
 *          The interrupt handler and the transfer start run from RAM
 *          (.ramtext): the radio's interrupt must not wait for the flash,
 *          which stalls while it is written.
 */

#include <string.h>

#include "ch.h"
#include "hal.h"
#include "platform_api.h"
#include "ll_api.h"
#include "btstack_event.h"

#include "ing916_2p4g.h"

/*===========================================================================*/
/* Hardware.                                                                 */
/*===========================================================================*/

#define LLE_BASE            0x40110000U
#define LLE(off)            (*(volatile uint32_t *)(LLE_BASE + (off)))
#define SYSCTRL(off)        (*(volatile uint32_t *)(0x40000000U + (off)))

#define LLE_CTRL            0x000U
#define LLE_CTRL2           0x004U
#define LLE_INT_EN          0x050U
#define LLE_INT_STATUS      0x054U
#define LLE_RAW_STATUS      0x058U
#define LLE_INT_CLEAR       0x05CU
#define LLE_SAVED_064       0x064U
#define LLE_078             0x078U
#define LLE_START           0x100U
#define LLE_START_SLOT      0x104U
#define LLE_START_SLOT_HI   0x108U
#define LLE_DESC_ADDR       0x10CU
#define LLE_214             0x214U
#define LLE_TIMER_SLOT      0x32CU
#define LLE_TIMER_SLOT_HI   0x330U
#define LLE_TIMER_US        0x334U
#define LLE_TIMER_LATCH     0x338U
#define LLE_400             0x400U
#define LLE_404             0x404U
#define LLE_RF_CTRL         0x408U
#define LLE_RF_DATA         0x40CU
#define LLE_41C             0x41CU

#define INT_TX              (1U << 1)
#define INT_RX              (1U << 2)
#define INT_ACC_MATCH       (1U << 4)
#define INT_EVENT           (1U << 8)
#define INT_READY           (1U << 12)

#define RF_FREQ             0x22U
#define RF_3B               0x3BU

#define LLE_IRQ             12U
#define LLE_EXCEPTION       (16U + LLE_IRQ)

#define DESC_SIZE           0x2C4U
#define BUF_SIZE            0x136U

#define SLOT_US             625U
#define LEAD_US             175U

#define WAIT_LOOPS          100000U

/* Descriptor block words. */
#define D_ROLE              (0x00U / 4U)
#define D_TX                (0x04U / 4U)
#define D_RX                (0x08U / 4U)
#define D_AA                (0x0CU / 4U)
#define D_CRC               (0x10U / 4U)
#define D_WHITE             (0x14U / 4U)
#define D_POWER             (0x1CU / 4U)
#define D_TIMEOUT           (0x20U / 4U)
#define D_OFFSET            (0x24U / 4U)
#define D_28                (0x28U / 4U)
#define D_30                (0x30U / 4U)
#define D_5C                (0x5CU / 4U)
#define D_60                (0x60U / 4U)

#define RAMFUNC             __attribute__((section(".ramtext"), noinline))

/*===========================================================================*/
/* State.                                                                    */
/*===========================================================================*/

static ing916_2p4g_config_t     cfg;
static volatile bool            active;
static volatile bool            busy;
static uint32_t                 saved[7];
static volatile uint32_t       *desc;
static uint8_t                 *txbuf;
static volatile uint32_t       *rxbuf;
static ing916_2p4g_stats_t      stats;
static void                   (*callbacks[ING916_2P4G_CB_COUNT])(void);

static const uint32_t saved_regs[7] = {
  LLE_CTRL, LLE_INT_EN, LLE_400, LLE_404, LLE_RF_CTRL, LLE_RF_DATA,
  LLE_SAVED_064
};

/*===========================================================================*/
/* Helpers.                                                                  */
/*===========================================================================*/

static inline __attribute__((always_inline))
void field(uint32_t off, unsigned lsb, unsigned width, uint32_t v) {
  uint32_t mask = ((width < 32U) ? ((1U << width) - 1U) : 0xFFFFFFFFU) << lsb;

  LLE(off) = (LLE(off) & ~mask) | ((v << lsb) & mask);
}

static inline __attribute__((always_inline))
void bit(uint32_t off, unsigned n, bool v) {
  field(off, n, 1U, v ? 1U : 0U);
}

static bool wait_clear(uint32_t off, uint32_t mask) {
  for (uint32_t i = 0U; i < WAIT_LOOPS; i++) {
    if ((LLE(off) & mask) == 0U) {
      return true;
    }
  }
  return false;
}

/* RF access port. */
static void rf_write(uint8_t reg, uint16_t v) {
  field(LLE_RF_DATA, 16U, 16U, v);
  field(LLE_RF_CTRL, 0U, 8U, reg);
  bit(LLE_RF_CTRL, 9U, true);
  (void)wait_clear(LLE_RF_CTRL, 1U << 9);
}

/* A few microseconds, longer than the library's 80 loop iterations. */
static void short_delay(void) {
  for (volatile uint32_t i = 0U; i < 1000U; i++) {
  }
}

/* Radio block reset pulse, on entry and exit. */
static void reset_pulse(void) {
  SYSCTRL(0x20U) &= ~(1U << 9);
  SYSCTRL(0x28U) &= ~(1U << 25);
  LLE(LLE_CTRL2) |= 1U << 4;
  SYSCTRL(0x24U) &= ~(1U << 25);
  short_delay();
  SYSCTRL(0x20U) |= 1U << 9;
  SYSCTRL(0x28U) |= 1U << 25;
  SYSCTRL(0x24U) |= 1U << 25;
}

/* The three areas come from the controller heap: allocated on entry, freed
   on exit (btstack_reset() is said to empty the heap; freeing first doesn't
   depend on it). */
static void free_buffers(void) {
  if (rxbuf != NULL) {
    ll_free((void *)rxbuf);
  }
  if (txbuf != NULL) {
    ll_free(txbuf);
  }
  if (desc != NULL) {
    ll_free((void *)desc);
  }
  desc  = NULL;
  txbuf = NULL;
  rxbuf = NULL;
}

static bool alloc_buffers(void) {
  stats.heap_at_enter = (uint32_t)ll_get_heap_free_size();
  desc  = (volatile uint32_t *)ll_malloc(DESC_SIZE);
  txbuf = (uint8_t *)ll_malloc(BUF_SIZE);
  rxbuf = (volatile uint32_t *)ll_malloc(BUF_SIZE);
  if (desc == NULL || txbuf == NULL || rxbuf == NULL) {
    stats.alloc_fails++;
    free_buffers();
    return false;
  }
  memset((void *)desc, 0, DESC_SIZE);
  memset(txbuf, 0, BUF_SIZE);
  memset((void *)rxbuf, 0, BUF_SIZE);
  return true;
}

static inline __attribute__((always_inline)) uint32_t role_word(void) {
  uint32_t p = cfg.phy & 3U;

  return (cfg.role == ING916_2P4G_SLAVE ? 0x0C000100U : 0x08000000U) |
         p | (p << 2);
}

static ing916_2p4g_status_t check_idle(void) {
  if (!active) {
    return ING916_2P4G_MODE_ERROR;
  }
  if (busy) {
    return ING916_2P4G_TX_BUSY;
  }
  return ING916_2P4G_OK;
}

/* The exit sequence, also used when an entry fails half way. */
static void exit_sequence(void) {
  active = false;
  reset_pulse();
  LLE(LLE_INT_CLEAR) = 0xFFFFFFFFU;
  rf_write(RF_FREQ, (uint16_t)(cfg.mhz * 4U));
  busy = false;
  for (unsigned i = 0U; i < 7U; i++) {
    LLE(saved_regs[i]) = saved[i];
  }
  free_buffers();
  stats.heap_at_leave = (uint32_t)ll_get_heap_free_size();
  stats.leaves++;
  (void)btstack_reset();
}

/*===========================================================================*/
/* Interrupt table.                                                          */
/*===========================================================================*/

/* The LLE interrupt is the platform's BLE controller's: the platform's table
   (wherever VTOR points) is copied to RAM with exception 28 wrapped, so that
   the driver sees it first while in the mode. */
#define VEC_MAX_LINES       64U

static __attribute__((aligned(512))) uint32_t vectors[16U + VEC_MAX_LINES];
static void (*platform_lle_isr)(void);

RAMFUNC static void lle_isr(void) {
  if (!ing916_2p4g_irq()) {
    platform_lle_isr();
  }
}

/*===========================================================================*/
/* API.                                                                      */
/*===========================================================================*/

/**
 * @brief   Routes the LLE interrupt through the driver.
 * @details Call once, before the first ing916_2p4g_enter(), with the
 *          platform's BLE stack running. Outside the mode the interrupt
 *          goes on to the platform.
 */
void ing916_2p4g_init(void) {
  const uint32_t *old = (const uint32_t *)SCB->VTOR;
  uint32_t lines = ((SCnSCB->ICTR & 0xFU) + 1U) * 32U;
  uint32_t n = 16U + (lines > VEC_MAX_LINES ? VEC_MAX_LINES : lines);

  if (old == vectors) {
    return;
  }
  chSysLock();
  for (uint32_t i = 0U; i < n; i++) {
    vectors[i] = old[i];
  }
  platform_lle_isr = (void (*)(void))vectors[LLE_EXCEPTION];
  vectors[LLE_EXCEPTION] = (uint32_t)lle_isr;
  __DSB();
  SCB->VTOR = (uint32_t)vectors;
  __DSB();
  __ISB();
  chSysUnlock();
}

/**
 * @brief   Enters the 2.4 GHz mode.
 * @details Runs on the platform's BLE host thread (it allocates from the
 *          controller heap), with the BLE controller told to leave the radio
 *          alone (PLATFORM_CFG_LL_DBG_FLAGS 0x20).
 */
ing916_2p4g_status_t ing916_2p4g_enter(const ing916_2p4g_config_t *c) {
  if (active) {
    return ING916_2P4G_MODE_ERROR;
  }
  if (c->mhz < ING916_2P4G_MHZ_MIN || c->mhz > ING916_2P4G_MHZ_MAX) {
    return ING916_2P4G_PARAM_ERROR;
  }
  cfg = *c;
  if (cfg.tx_power > 63U) {
    cfg.tx_power = 63U;
  }
  for (unsigned i = 0U; i < 7U; i++) {
    saved[i] = LLE(saved_regs[i]);
  }
  if (!alloc_buffers()) {
    return ING916_2P4G_NO_MEMORY;
  }
  stats.enters++;

  reset_pulse();
  busy   = false;
  active = true;
  SYSCTRL(0x08U) &= ~(1U << 1);
  SYSCTRL(0x0CU) |= 1U << 2;
  SYSCTRL(0x14U) |= 1U << 0;
  NVIC_ClearPendingIRQ((IRQn_Type)LLE_IRQ);
  NVIC_EnableIRQ((IRQn_Type)LLE_IRQ);
  SYSCTRL(0x08U) &= ~(1U << 1);

  /* Setup, with the interrupt off. */
  NVIC_DisableIRQ((IRQn_Type)LLE_IRQ);
  __DSB();
  __ISB();
  LLE(LLE_CTRL) |= 1U << 0;
  LLE(LLE_INT_EN) |= 1U << 12;
  field(LLE_400, 16U, 8U, 0x17U);
  field(LLE_404, 0U, 3U, 1U);
  LLE(LLE_INT_CLEAR) |= INT_READY;
  LLE(LLE_400) |= 1U << 1;
  bit(LLE_CTRL, 4U, cfg.whitening);
  field(LLE_CTRL, 16U, 10U, 14U);
  LLE(LLE_INT_EN) |= INT_EVENT;
  bit(LLE_INT_EN, 2U, cfg.rx_irq);
  bit(LLE_INT_EN, 1U, cfg.tx_irq);
  bit(LLE_INT_EN, 4U, cfg.acc_match_irq);
  LLE(LLE_INT_EN) |= 1U << 13;
  LLE(LLE_CTRL) |= 1U << 2;
  field(LLE_214, 0U, 6U, 0U);
  field(LLE_214, 12U, 6U, 0U);
  field(LLE_078, 0U, 16U, 15U);
  field(LLE_078, 16U, 16U, 15U);
  field(LLE_41C, 0U, 8U, 0x93U);
  field(LLE_41C, 12U, 8U, cfg.phy == ING916_2P4G_PHY_2M ? 0x6EU : 0x64U);

  desc[D_TX]      = (uint32_t)txbuf;
  desc[D_RX]      = (uint32_t)rxbuf | 0x80000000U;
  desc[D_AA]      = cfg.access_address;
  desc[D_CRC]     = cfg.crc_init;
  desc[D_WHITE]   = (uint32_t)(cfg.white_index & 0x3FU) << 8;
  desc[D_POWER]   = ((uint32_t)cfg.tx_power << 24) + 0x7FU;
  desc[D_TIMEOUT] = 0x10001U | ((uint32_t)(cfg.rx_timeout & 0x3FFFU) << 1);
  desc[D_28]      = 0xFFFF0000U;
  desc[D_30]      = 0x00120000U;
  desc[D_5C]      = 0U;
  desc[D_60]      = 0U;
  rxbuf[0] = (((uint32_t)rxbuf + 0x117U) & ~3U) + 4U;
  for (unsigned i = 1U; i <= 5U; i++) {
    rxbuf[i] = 0U;
  }

  for (uint32_t i = 0U; (LLE(LLE_RAW_STATUS) & INT_READY) == 0U; i++) {
    if (i >= WAIT_LOOPS) {
      exit_sequence();
      return ING916_2P4G_HW_ERROR;
    }
  }
  LLE(LLE_INT_CLEAR) |= INT_READY;
  rf_write(RF_FREQ, (uint16_t)(cfg.mhz * 4U + 1U));
  rf_write(RF_3B, 0x5A3CU);
  NVIC_ClearPendingIRQ((IRQn_Type)LLE_IRQ);
  NVIC_EnableIRQ((IRQn_Type)LLE_IRQ);

  LLE(LLE_CTRL) &= ~(1U << 28);
  return ING916_2P4G_OK;
}

/**
 * @brief   Leaves the 2.4 GHz mode.
 * @details Runs on the platform's BLE host thread. Ends with
 *          btstack_reset(): the BLE stack restarts and reports an HCI reset;
 *          the app then sets PLATFORM_CFG_LL_DBG_FLAGS back (0x10).
 */
ing916_2p4g_status_t ing916_2p4g_leave(void) {
  ing916_2p4g_status_t st = check_idle();

  if (st != ING916_2P4G_OK) {
    return st;
  }
  exit_sequence();
  return ING916_2P4G_OK;
}

bool ing916_2p4g_active(void) {
  return active;
}

/**
 * @brief   Counters, and the controller heap's free size around the mode.
 */
const ing916_2p4g_stats_t *ing916_2p4g_get_stats(void) {
  return &stats;
}

ing916_2p4g_status_t ing916_2p4g_set_mhz(uint16_t mhz) {
  ing916_2p4g_status_t st = check_idle();

  if (st != ING916_2P4G_OK) {
    return st;
  }
  if (mhz < ING916_2P4G_MHZ_MIN || mhz > ING916_2P4G_MHZ_MAX) {
    return ING916_2P4G_PARAM_ERROR;
  }
  cfg.mhz = mhz;
  rf_write(RF_FREQ, (uint16_t)(mhz * 4U + 1U));
  return ING916_2P4G_OK;
}

ing916_2p4g_status_t ing916_2p4g_set_access_address(uint32_t aa) {
  ing916_2p4g_status_t st = check_idle();

  if (st != ING916_2P4G_OK) {
    return st;
  }
  cfg.access_address = aa;
  desc[D_AA] = aa;
  return ING916_2P4G_OK;
}

ing916_2p4g_status_t ing916_2p4g_set_tx_power(uint8_t power) {
  ing916_2p4g_status_t st = check_idle();

  if (st != ING916_2P4G_OK) {
    return st;
  }
  if (power > 63U) {
    power = 63U;
  }
  cfg.tx_power = power;
  desc[D_POWER] = ((uint32_t)power << 24) + 0x7FU;
  return ING916_2P4G_OK;
}

/**
 * @brief   Starts one acknowledged transfer: @p data out, the reply in.
 * @details The event callback runs when it ends; then
 *          ing916_2p4g_read_reply() has the result.
 */
RAMFUNC ing916_2p4g_status_t ing916_2p4g_send(uint8_t len,
                                               const uint8_t *data) {
  uint8_t *el = txbuf;
  uint32_t slot, hi, left, offset;

  if (!active) {
    return ING916_2P4G_MODE_ERROR;
  }
  if (busy) {
    return ING916_2P4G_TX_BUSY;
  }
  busy = true;

  desc[D_ROLE] = role_word();
  if (cfg.role == ING916_2P4G_SLAVE) {
    uint32_t *w = (uint32_t *)txbuf;
    w[0] = (uint32_t)txbuf + 16U;
    w[1] = 16U;
    w[2] = 0U;
    el = txbuf + 16U;
  }
  ((uint32_t *)el)[0] = (((uint32_t)el + 12U + len) & ~3U) + 4U;
  ((uint32_t *)el)[1] = 0x2000U | ((uint32_t)len << 5);
  ((uint32_t *)el)[2] = 0U;
  for (unsigned i = 0U; i < len; i++) {
    el[12U + i] = data[i];
  }
  rxbuf[1] = 0U;
  rxbuf[2] = 0U;
  rxbuf[5] = 0x2C000U;
  desc[D_WHITE] = (uint32_t)(cfg.white_index & 0x3FU) << 8;

  __disable_irq();
  LLE(LLE_TIMER_LATCH) |= 1U;
  for (uint32_t i = 0U; (LLE(LLE_TIMER_LATCH) & 1U) != 0U; i++) {
    if (i >= WAIT_LOOPS) {
      busy = false;
      __enable_irq();
      return ING916_2P4G_HW_ERROR;
    }
  }
  slot = LLE(LLE_TIMER_SLOT);
  hi   = LLE(LLE_TIMER_SLOT_HI);
  left = LLE(LLE_TIMER_US) & 0x3FFU;
  LLE(LLE_DESC_ADDR) = (uint32_t)desc;
  if (left > LEAD_US) {
    offset = left - LEAD_US;
  }
  else {
    slot++;
    if (slot == 0U) {
      hi++;
    }
    offset = SLOT_US - (LEAD_US - left);
  }
  LLE(LLE_START_SLOT) = slot;
  field(LLE_START_SLOT_HI, 0U, 8U, hi);
  desc[D_OFFSET] = (SLOT_US - offset) << 16;
  LLE(LLE_START) |= 1U;
  __enable_irq();
  return ING916_2P4G_OK;
}

/**
 * @brief   The result of the last transfer.
 * @return  ING916_2P4G_OK with @p rx filled, ING916_2P4G_CRC_ERROR, or
 *          ING916_2P4G_TIMEOUT (no reply).
 */
RAMFUNC ing916_2p4g_status_t ing916_2p4g_read_reply(ing916_2p4g_rx_t *rx) {
  uint32_t status = rxbuf[1];
  uint32_t err = (rxbuf[2] >> 1) & 0xFFU;
  const uint8_t *p = (const uint8_t *)rxbuf + 24U;

  rx->len = 0U;
  if ((status & (1U << 13)) != 0U && err == 0U) {
    rx->len  = (uint8_t)(status >> 5);
    rx->rssi = (int8_t)(status >> 22);
    for (unsigned i = 0U; i < rx->len; i++) {
      rx->data[i] = p[i];
    }
    return ING916_2P4G_OK;
  }
  return err == 4U ? ING916_2P4G_CRC_ERROR : ING916_2P4G_TIMEOUT;
}

/**
 * @brief   Clears the transfer-ended interrupt (the driver also does it
 *          before the event callback).
 */
RAMFUNC void ing916_2p4g_clear_event(void) {
  LLE(LLE_INT_CLEAR) |= INT_EVENT;
}

void ing916_2p4g_set_callback(ing916_2p4g_cb_t type, void (*fn)(void)) {
  if ((unsigned)type < (unsigned)ING916_2P4G_CB_COUNT) {
    callbacks[type] = fn;
  }
}

/**
 * @brief   The LLE interrupt in the mode.
 * @return  false when it isn't the driver's (outside the mode, or none of
 *          its sources): the platform's handler gets it.
 * @note    The RX, TX and access-match interrupts are only enabled on
 *          request (the config's *_irq fields); their callbacks must clear
 *          them. They are untested.
 */
RAMFUNC bool ing916_2p4g_irq(void) {
  uint32_t st;
  bool handled = false;

  if (!active) {
    return false;
  }
  st = LLE(LLE_INT_STATUS);
  if ((st & INT_RX) != 0U) {
    handled = true;
    if (callbacks[ING916_2P4G_CB_RX] != NULL) {
      callbacks[ING916_2P4G_CB_RX]();
    }
  }
  if ((st & INT_TX) != 0U) {
    handled = true;
    if (callbacks[ING916_2P4G_CB_TX] != NULL) {
      callbacks[ING916_2P4G_CB_TX]();
    }
  }
  if ((st & INT_ACC_MATCH) != 0U) {
    handled = true;
    if (callbacks[ING916_2P4G_CB_ACC_MATCH] != NULL) {
      callbacks[ING916_2P4G_CB_ACC_MATCH]();
    }
  }
  if ((st & INT_EVENT) != 0U) {
    handled = true;
    LLE(LLE_DESC_ADDR) &= ~0x3FFFFU;
    LLE(LLE_INT_CLEAR) |= INT_EVENT;
    busy = false;
    if (callbacks[ING916_2P4G_CB_EVENT] != NULL) {
      callbacks[ING916_2P4G_CB_EVENT]();
    }
  }
  return handled;
}
