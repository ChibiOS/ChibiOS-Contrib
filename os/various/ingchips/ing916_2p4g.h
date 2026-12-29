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
 * @file    ing916_2p4g.h
 * @brief   INGCHIPS proprietary 2.4 GHz mode, open driver (master side).
 * @details Drives the link-layer engine in INGCHIPS's proprietary 2.4 GHz
 *          mode, as described in ING916_2P4G.md: enter and leave the
 *          mode, channel, access address and TX power, and acknowledged
 *          transfers (a frame out, the slave's acknowledgement payload
 *          back). It needs the platform's BLE host running (the buffers
 *          come from the controller heap, leaving the mode resets the BLE
 *          stack), and the app routes IRQ 12 to ing916_2p4g_irq() while in
 *          the mode.
 */

#ifndef ING916_2P4G_H
#define ING916_2P4G_H

#include <stdbool.h>
#include <stdint.h>

/** @brief Role. */
#define ING916_2P4G_MASTER          0U
#define ING916_2P4G_SLAVE           1U

/** @brief PHY. */
#define ING916_2P4G_PHY_1M          0U
#define ING916_2P4G_PHY_2M          1U
#define ING916_2P4G_PHY_CODED_S2    2U
#define ING916_2P4G_PHY_CODED_S8    3U

/** @brief Frequency range, MHz. */
#define ING916_2P4G_MHZ_MIN         2300U
#define ING916_2P4G_MHZ_MAX         2500U

/**
 * @brief   Results. The numbers are those of INGCHIPS's 2.4G library, so
 *          that code written for it can count them the same way.
 */
typedef enum {
  ING916_2P4G_OK = 0,
  ING916_2P4G_MODE_ERROR = 1,       /**< Not in (or already in) the mode.   */
  ING916_2P4G_TIMEOUT = 2,          /**< No reply.                          */
  ING916_2P4G_CRC_ERROR = 3,        /**< A reply with a bad CRC.            */
  ING916_2P4G_TX_BUSY = 4,          /**< A transfer is running.             */
  ING916_2P4G_RX_BUSY = 5,          /**< A reception is running.            */
  ING916_2P4G_PARAM_ERROR = 6,      /**< A parameter out of range.          */
  ING916_2P4G_NO_MEMORY = 7,        /**< The controller heap is full.       */
  ING916_2P4G_HW_ERROR = 8          /**< The radio didn't get ready.        */
} ing916_2p4g_status_t;

/**
 * @brief   Link settings.
 */
typedef struct {
  uint8_t   role;                   /**< ING916_2P4G_MASTER or _SLAVE.      */
  uint8_t   phy;                    /**< ING916_2P4G_PHY_*.                 */
  uint16_t  mhz;                    /**< Frequency, 2300-2500 MHz.          */
  uint32_t  access_address;
  uint32_t  crc_init;               /**< 24 bits.                           */
  uint8_t   tx_power;               /**< 0-63.                              */
  bool      whitening;
  uint8_t   white_index;            /**< Whitening seed, 0-39.              */
  uint16_t  rx_timeout;             /**< Slave receive timeout, 625 us units
                                         (14 bits).                         */
  bool      rx_irq;                 /**< Interrupt on a received packet.    */
  bool      tx_irq;                 /**< Interrupt on a sent packet.        */
  bool      acc_match_irq;          /**< Interrupt on an access address
                                         match.                             */
} ing916_2p4g_config_t;

/**
 * @brief   A reply (the slave's acknowledgement payload).
 */
typedef struct {
  uint8_t   len;
  int8_t    rssi;
  uint8_t   data[256];
} ing916_2p4g_rx_t;

/**
 * @brief   Callbacks, run from the LLE interrupt (not a ChibiOS ISR).
 */
typedef enum {
  ING916_2P4G_CB_EVENT = 0,         /**< A transfer ended (reply or not).   */
  ING916_2P4G_CB_RX,                /**< A packet was received.             */
  ING916_2P4G_CB_TX,                /**< A packet was sent.                 */
  ING916_2P4G_CB_ACC_MATCH,         /**< The access address matched.        */
  ING916_2P4G_CB_COUNT
} ing916_2p4g_cb_t;

/**
 * @brief   Counters.
 */
typedef struct {
  uint32_t  enters;                 /**< Entries into the mode.             */
  uint32_t  leaves;                 /**< Exits, including failed entries.   */
  uint32_t  alloc_fails;            /**< Controller heap full on entry.     */
  uint32_t  heap_at_enter;          /**< Controller heap free, last entry,
                                         before allocating.                 */
  uint32_t  heap_at_leave;          /**< The same, last exit, after freeing
                                         and before btstack_reset().        */
} ing916_2p4g_stats_t;

#ifdef __cplusplus
extern "C" {
#endif
  void ing916_2p4g_init(void);
  ing916_2p4g_status_t ing916_2p4g_enter(const ing916_2p4g_config_t *cfg);
  ing916_2p4g_status_t ing916_2p4g_leave(void);
  bool ing916_2p4g_active(void);
  const ing916_2p4g_stats_t *ing916_2p4g_get_stats(void);
  ing916_2p4g_status_t ing916_2p4g_set_mhz(uint16_t mhz);
  ing916_2p4g_status_t ing916_2p4g_set_access_address(uint32_t aa);
  ing916_2p4g_status_t ing916_2p4g_set_tx_power(uint8_t power);
  ing916_2p4g_status_t ing916_2p4g_send(uint8_t len, const uint8_t *data);
  ing916_2p4g_status_t ing916_2p4g_read_reply(ing916_2p4g_rx_t *rx);
  void ing916_2p4g_clear_event(void);
  void ing916_2p4g_set_callback(ing916_2p4g_cb_t type, void (*fn)(void));
  bool ing916_2p4g_irq(void);
#ifdef __cplusplus
}
#endif

#endif /* ING916_2P4G_H */
