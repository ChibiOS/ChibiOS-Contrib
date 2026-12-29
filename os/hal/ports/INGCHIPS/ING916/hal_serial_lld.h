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
 * @file    ING916/hal_serial_lld.h
 * @brief   ING916 serial (UART) low level driver header.
 * @details SD1 and SD2 are UART0 and UART1, ARM PL011 UARTs clocked from
 *          the 24 MHz oscillator (up to 1.5 Mbit/s). TX and RX go on the pads
 *          SerialConfig names, among those the pin controller allows for
 *          them (a pad it refuses is a failed debug check). Reception
 *          and transmission are interrupt driven through the FIFOs.
 *          CHN_TRANSMISSION_END is not reported: the UART has no interrupt
 *          for the end of the last stop bit.
 *
 * @addtogroup SERIAL
 * @{
 */

#ifndef HAL_SERIAL_LLD_H
#define HAL_SERIAL_LLD_H

#if (HAL_USE_SERIAL == TRUE) || defined(__DOXYGEN__)

/*===========================================================================*/
/* Driver constants.                                                         */
/*===========================================================================*/

/**
 * @name    SerialConfig.lcr_h values (PL011 UARTLCR_H)
 * @{
 */
#define ING916_SD_LCR_PARITY_EVEN           ((1U << 1) | (1U << 2))
#define ING916_SD_LCR_PARITY_ODD            (1U << 1)
#define ING916_SD_LCR_STOP2                 (1U << 3)
#define ING916_SD_LCR_BITS_5                (0U << 5)
#define ING916_SD_LCR_BITS_6                (1U << 5)
#define ING916_SD_LCR_BITS_7                (2U << 5)
#define ING916_SD_LCR_BITS_8                (3U << 5)
/** @} */

/*===========================================================================*/
/* Driver pre-compile time settings.                                         */
/*===========================================================================*/

/**
 * @name    Configuration options
 * @{
 */
/**
 * @brief   SD1 (UART0) enable switch.
 */
#if !defined(ING916_SERIAL_USE_UART0) || defined(__DOXYGEN__)
#define ING916_SERIAL_USE_UART0             FALSE
#endif

/**
 * @brief   SD2 (UART1) enable switch.
 */
#if !defined(ING916_SERIAL_USE_UART1) || defined(__DOXYGEN__)
#define ING916_SERIAL_USE_UART1             FALSE
#endif
/** @} */

/*===========================================================================*/
/* Derived constants and error checks.                                       */
/*===========================================================================*/

#if (ING916_SERIAL_USE_UART0 == FALSE) && (ING916_SERIAL_USE_UART1 == FALSE)
#error "SERIAL driver activated but no UART peripheral assigned"
#endif

/*===========================================================================*/
/* Driver data structures and types.                                         */
/*===========================================================================*/

/**
 * @brief   ING916 Serial Driver configuration structure.
 * @details Zero lcr_h means 8 data bits, no parity, one stop bit.
 */
typedef struct {
  /**
   * @brief Bit rate.
   */
  uint32_t                  speed;
  /**
   * @brief Pad driven by TX, ING916_NO_PAD for none.
   */
  uint8_t                   tx_pad;
  /**
   * @brief Pad read as RX, ING916_NO_PAD for none. It is pulled up.
   */
  uint8_t                   rx_pad;
  /**
   * @brief Frame format, ING916_SD_LCR_* values or 0 for 8N1.
   */
  uint8_t                   lcr_h;
  /**
   * @brief The UART's internal loopback (TX to RX, pads unused).
   */
  bool                      loopback;
} SerialConfig;

/**
 * @brief   @p SerialDriver specific data.
 */
#define _serial_driver_data                                                 \
  _base_asynchronous_channel_data                                           \
  /* Driver state.*/                                                        \
  sdstate_t                 state;                                          \
  /* Input queue.*/                                                         \
  input_queue_t             iqueue;                                         \
  /* Output queue.*/                                                        \
  output_queue_t            oqueue;                                         \
  /* Input circular buffer.*/                                               \
  uint8_t                   ib[SERIAL_BUFFERS_SIZE];                        \
  /* Output circular buffer.*/                                              \
  uint8_t                   ob[SERIAL_BUFFERS_SIZE];                        \
  /* End of the mandatory fields.*/                                         \
  /* UART registers.*/                                                      \
  UART_TypeDef              *uart;                                          \
  /* UART index, 0 or 1.*/                                                  \
  uint8_t                   index;                                          \
  /* Pads in use, for stop.*/                                               \
  uint8_t                   tx_pad;                                         \
  uint8_t                   rx_pad;

/*===========================================================================*/
/* Driver macros.                                                            */
/*===========================================================================*/

/*===========================================================================*/
/* External declarations.                                                    */
/*===========================================================================*/

#if (ING916_SERIAL_USE_UART0 == TRUE) && !defined(__DOXYGEN__)
extern SerialDriver SD1;
#endif

#if (ING916_SERIAL_USE_UART1 == TRUE) && !defined(__DOXYGEN__)
extern SerialDriver SD2;
#endif

#ifdef __cplusplus
extern "C" {
#endif
  void sd_lld_init(void);
  void sd_lld_start(SerialDriver *sdp, const SerialConfig *config);
  void sd_lld_stop(SerialDriver *sdp);
#ifdef __cplusplus
}
#endif

#endif /* HAL_USE_SERIAL == TRUE */

#endif /* HAL_SERIAL_LLD_H */

/** @} */
