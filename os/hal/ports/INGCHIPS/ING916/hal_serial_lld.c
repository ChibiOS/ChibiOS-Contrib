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
 * @file    ING916/hal_serial_lld.c
 * @brief   ING916 serial (UART) low level driver code.
 * @details The UARTs are PL011s (ingsoc.h UART_TypeDef names its
 *          registers): DataRead is UARTDR, Flag UARTFR, IntBaudDivisor and
 *          FractBaudDivisor UARTIBRD/FBRD, LineCon_H UARTLCR_H, Control
 *          UARTCR, FifoSelect UARTIFLS, IntMask UARTIMSC, Interrupt UARTMIS
 *          and IntClear UARTICR (FifoSelect's RX level is at bit 8, as the
 *          SDK writes it). The PL011's transmit interrupt only fires
 *          when the FIFO level crosses its threshold, so the output notify
 *          fills the FIFO itself before enabling it.
 *
 * @addtogroup SERIAL
 * @{
 */

#include "hal.h"

#if (HAL_USE_SERIAL == TRUE) || defined(__DOXYGEN__)

#include "peripheral_pinctrl.h"

/*===========================================================================*/
/* Driver local definitions.                                                 */
/*===========================================================================*/

#define FR_RXFE                     (1U << 4)
#define FR_TXFF                     (1U << 5)

#define DR_ERRORS                   (0xFU << 8)
#define DR_FE                       (1U << 8)
#define DR_PE                       (1U << 9)
#define DR_BE                       (1U << 10)
#define DR_OE                       (1U << 11)

#define LCR_FEN                     (1U << 4)

#define CR_UARTEN                   (1U << 0)
#define CR_LBE                      (1U << 7)
#define CR_TXE                      (1U << 8)
#define CR_RXE                      (1U << 9)

#define INT_RX                      (1U << 4)
#define INT_TX                      (1U << 5)
#define INT_RT                      (1U << 6)
#define INT_FE                      (1U << 7)
#define INT_PE                      (1U << 8)
#define INT_BE                      (1U << 9)
#define INT_OE                      (1U << 10)
#define INT_ALL                     0x7FFU

/* Interrupt FIFO levels: RX at 1/2 full, TX at 1/8 full. The RX level
   field is at bit 8 on the ING916 (bit 3 on ARM's PL011).*/
#define IFLS_RX_HALF                (2U << 8)
#define IFLS_TX_EIGHTH              (0U << 0)

/*===========================================================================*/
/* Driver exported variables.                                                */
/*===========================================================================*/

#if (ING916_SERIAL_USE_UART0 == TRUE) || defined(__DOXYGEN__)
SerialDriver SD1;
#endif

#if (ING916_SERIAL_USE_UART1 == TRUE) || defined(__DOXYGEN__)
SerialDriver SD2;
#endif

/*===========================================================================*/
/* Driver local variables and types.                                         */
/*===========================================================================*/

static const SerialConfig default_config = {
  .speed = SERIAL_DEFAULT_BITRATE, .tx_pad = ING916_NO_PAD,
  .rx_pad = ING916_NO_PAD, .lcr_h = 0U, .loopback = false
};

static const struct {
  UART_TypeDef                  *uart;
  SYSCTRL_Item                  gate;
  platform_irq_callback_type_t  irq;
  io_source_t                   tx_source;
} uarts[2] = {
  {APB_UART0, SYSCTRL_ITEM_APB_UART0, PLATFORM_CB_IRQ_UART0,
   IO_SOURCE_UART0_TXD},
  {APB_UART1, SYSCTRL_ITEM_APB_UART1, PLATFORM_CB_IRQ_UART1,
   IO_SOURCE_UART1_TXD}
};

/*===========================================================================*/
/* Driver local functions.                                                   */
/*===========================================================================*/

/* Moves bytes from the output queue to the FIFO; with the queue empty,
   stops the transmit interrupt. Called with the system locked.*/
static void fill_tx(SerialDriver *sdp) {
  UART_TypeDef *u = sdp->uart;

  while ((u->Flag & FR_TXFF) == 0U) {
    msg_t b = oqGetI(&sdp->oqueue);
    if (b < MSG_OK) {
      u->IntMask &= ~INT_TX;
      chnAddFlagsI(sdp, CHN_OUTPUT_EMPTY);
      return;
    }
    u->DataRead = (uint32_t)b;
  }
  u->IntMask |= INT_TX;
}

static void notify(io_queue_t *qp) {
  SerialDriver *sdp = (SerialDriver *)qp->q_link;

  /* Primed here: the interrupt only fires on the FIFO level crossing.*/
  if ((sdp->uart->IntMask & INT_TX) == 0U) {
    fill_tx(sdp);
  }
}

static void serve_interrupt(SerialDriver *sdp) {
  UART_TypeDef *u = sdp->uart;
  uint32_t mis = u->Interrupt;

  u->IntClear = mis & (INT_RX | INT_RT | INT_FE | INT_PE | INT_BE | INT_OE);

  osalSysLockFromISR();
  if ((mis & (INT_RX | INT_RT | INT_FE | INT_PE | INT_BE | INT_OE)) != 0U) {
    while ((u->Flag & FR_RXFE) == 0U) {
      uint32_t d = u->DataRead;
      if ((d & DR_ERRORS) != 0U) {
        eventflags_t sts = 0U;
        if ((d & DR_OE) != 0U) {
          sts |= SD_OVERRUN_ERROR;
        }
        if ((d & DR_PE) != 0U) {
          sts |= SD_PARITY_ERROR;
        }
        if ((d & DR_FE) != 0U) {
          sts |= SD_FRAMING_ERROR;
        }
        if ((d & DR_BE) != 0U) {
          sts |= SD_BREAK_DETECTED;
        }
        chnAddFlagsI(sdp, sts);
        u->StatusClear = 0U;
        if ((d & (DR_FE | DR_PE | DR_BE)) != 0U) {
          continue;
        }
      }
      sdIncomingDataI(sdp, (uint8_t)d);
    }
  }
  if ((mis & INT_TX) != 0U) {
    fill_tx(sdp);
  }
  osalSysUnlockFromISR();
}

static ING916_IRQ_HANDLER(uart_isr) {
  OSAL_IRQ_PROLOGUE();
  serve_interrupt((SerialDriver *)user_data);
  OSAL_IRQ_EPILOGUE();
  return 0U;
}

/*===========================================================================*/
/* Driver exported functions.                                                */
/*===========================================================================*/

/**
 * @brief   Low level serial driver initialization.
 *
 * @notapi
 */
void sd_lld_init(void) {

#if ING916_SERIAL_USE_UART0 == TRUE
  sdObjectInit(&SD1, NULL, notify);
  SD1.uart = APB_UART0;
  SD1.index = 0U;
  SD1.tx_pad = ING916_NO_PAD;
  SD1.rx_pad = ING916_NO_PAD;
#endif
#if ING916_SERIAL_USE_UART1 == TRUE
  sdObjectInit(&SD2, NULL, notify);
  SD2.uart = APB_UART1;
  SD2.index = 1U;
  SD2.tx_pad = ING916_NO_PAD;
  SD2.rx_pad = ING916_NO_PAD;
#endif
}

/**
 * @brief   Low level serial driver configuration and (re)start.
 *
 * @param[in] sdp       pointer to a @p SerialDriver object
 * @param[in] config    the architecture-dependent serial driver configuration.
 *                      If this parameter is set to @p NULL then a default
 *                      configuration is used.
 *
 * @notapi
 */
void sd_lld_start(SerialDriver *sdp, const SerialConfig *config) {
  UART_TypeDef *u = sdp->uart;
  uint32_t clk, div64;
  int r;

  if (config == NULL) {
    config = &default_config;
  }

  if (sdp->state == SD_STOP) {
    SYSCTRL_ClearClkGate(uarts[sdp->index].gate);
    ing916IrqRegister(uarts[sdp->index].irq, uart_isr, sdp);
  }

  /* Disabled while reconfigured.*/
  u->Control = 0U;
  u->IntMask = 0U;
  u->IntClear = INT_ALL;

  /* The 24 MHz oscillator: the HCLK may change with power saving.*/
  SYSCTRL_SelectUartClk((uart_port_t)sdp->index, SYSCTRL_CLK_SLOW);
  clk = SYSCTRL_GetSlowClk();
  osalDbgCheck((config->speed > 0U) && (config->speed <= clk / 16U));
  div64 = (uint32_t)((((uint64_t)clk * 4U) + (config->speed / 2U)) /
                     config->speed);
  u->IntBaudDivisor = div64 >> 6;
  u->FractBaudDivisor = div64 & 0x3FU;
  /* Written after the divisors, which it latches.*/
  u->LineCon_H = LCR_FEN | (config->lcr_h != 0U ? config->lcr_h :
                                                  ING916_SD_LCR_BITS_8);
  u->FifoSelect = IFLS_RX_HALF | IFLS_TX_EIGHTH;

  /* Pads.*/
  if (sdp->tx_pad != ING916_NO_PAD) {
    (void)PINCTRL_SetPadMux(sdp->tx_pad, IO_SOURCE_GPIO);
  }
  sdp->tx_pad = config->tx_pad;
  sdp->rx_pad = config->rx_pad;
  /* RX first: the SDK's input selection also sets the pad's output mux,
     which TX then takes over if both use the same pad.*/
  r = PINCTRL_SelUartIn((uart_port_t)sdp->index, config->rx_pad,
                        IO_NOT_A_PIN);
  osalDbgAssert(r == 0, "pad cannot be UART RX");
  if (config->rx_pad != ING916_NO_PAD) {
    (void)PINCTRL_Pull(config->rx_pad, PINCTRL_PULL_UP);
  }
  if (config->tx_pad != ING916_NO_PAD) {
    r = PINCTRL_SetPadMux(config->tx_pad, uarts[sdp->index].tx_source);
    osalDbgAssert(r == 0, "pad cannot be UART TX");
  }
  (void)r;

  /* Anything left in the receive FIFO goes.*/
  while ((u->Flag & FR_RXFE) == 0U) {
    (void)u->DataRead;
  }
  u->StatusClear = 0U;

  u->IntMask = INT_RX | INT_RT | INT_FE | INT_PE | INT_BE | INT_OE;
  u->Control = CR_UARTEN | CR_TXE | CR_RXE |
               (config->loopback ? CR_LBE : 0U);
}

/**
 * @brief   Low level serial driver stop.
 * @details De-initializes the UART, stops the associated clock, resets the
 *          interrupt vector.
 *
 * @param[in] sdp       pointer to a @p SerialDriver object
 *
 * @notapi
 */
void sd_lld_stop(SerialDriver *sdp) {
  UART_TypeDef *u = sdp->uart;

  if (sdp->state == SD_READY) {
    u->Control = 0U;
    u->IntMask = 0U;
    u->IntClear = INT_ALL;
    ing916IrqUnregister(uarts[sdp->index].irq);
    if (sdp->tx_pad != ING916_NO_PAD) {
      (void)PINCTRL_SetPadMux(sdp->tx_pad, IO_SOURCE_GPIO);
    }
    (void)PINCTRL_SelUartIn((uart_port_t)sdp->index, IO_NOT_A_PIN,
                            IO_NOT_A_PIN);
    sdp->tx_pad = ING916_NO_PAD;
    sdp->rx_pad = ING916_NO_PAD;
    SYSCTRL_SetClkGate(uarts[sdp->index].gate);
  }
}

#endif /* HAL_USE_SERIAL == TRUE */

/** @} */
