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
 * @file    ING916/hal_spi_v2_lld.c
 * @brief   ING916 SPI low level driver code.
 * @details Register use (ATCSPI200, ingsoc.h SSP_TypeDef, bit positions as
 *          in the SDK's peripheral_ssp.h): one command (a write to Cmd)
 *          moves at most 512 frames, so longer transfers run as several
 *          commands. The FIFOs are fed and drained from the threshold and
 *          end-of-transfer interrupts.
 *
 * @addtogroup SPI
 * @{
 */

#include "hal.h"

#if (HAL_USE_SPI == TRUE) || defined(__DOXYGEN__)

#include "peripheral_pinctrl.h"

/*===========================================================================*/
/* Driver local definitions.                                                 */
/*===========================================================================*/

#define TRANSFMT_CPHA               (1U << 0)
#define TRANSFMT_CPOL               (1U << 1)
#define TRANSFMT_LSB                (1U << 3)
#define TRANSFMT_DATALEN(n)         ((uint32_t)((n) - 1U) << 8)

#define TRANSCTRL_RDCNT(n)          ((uint32_t)((n) - 1U) << 0)
#define TRANSCTRL_WRCNT(n)          ((uint32_t)((n) - 1U) << 12)
#define TRANSCTRL_MODE_WRRD         (0U << 24)
#define TRANSCTRL_MODE_WRONLY       (1U << 24)

#define CTRL_SPIRST                 (1U << 0)
#define CTRL_RXFIFORST              (1U << 1)
#define CTRL_TXFIFORST              (1U << 2)
#define CTRL_RXTHRES(n)             ((uint32_t)(n) << 8)
#define CTRL_TXTHRES(n)             ((uint32_t)(n) << 16)

#define STATUS_ACTIVE               (1U << 0)
#define STATUS_RXEMPTY              (1U << 14)
#define STATUS_TXFULL               (1U << 23)

#define INT_RXFIFO                  (1U << 2)
#define INT_TXFIFO                  (1U << 3)
#define INT_END                     (1U << 4)
#define INT_ALL                     0x3FU

#define TIMING_DIV_MASK             0xFFU
#define TIMING_DIV_BYPASS           0xFFU

/* Frames per command (9-bit counts).*/
#define MAX_CHUNK                   512U

#define DUMMY                       0xFFFFFFFFU

/*===========================================================================*/
/* Driver exported variables.                                                */
/*===========================================================================*/

#if (ING916_SPI_USE_SPI0 == TRUE) || defined(__DOXYGEN__)
SPIDriver SPID1;
#endif

#if (ING916_SPI_USE_SPI1 == TRUE) || defined(__DOXYGEN__)
SPIDriver SPID2;
#endif

/*===========================================================================*/
/* Driver local variables and types.                                         */
/*===========================================================================*/

static const struct {
  SSP_TypeDef                   *ssp;
  SYSCTRL_Item                  gate;
  platform_irq_callback_type_t  irq;
  io_source_t                   mosi_source;
} spis[2] = {
  {AHB_SSP0, SYSCTRL_ITEM_AHB_SPI0, PLATFORM_CB_IRQ_SPI0,
   IO_SOURCE_SPI0_MOSI_OUT},
  {APB_SSP1, SYSCTRL_ITEM_APB_SPI1, PLATFORM_CB_IRQ_SPI1,
   IO_SOURCE_SPI1_MOSI_OUT}
};

/*===========================================================================*/
/* Driver local functions.                                                   */
/*===========================================================================*/

static uint32_t get_frame(SPIDriver *spip, size_t i) {

  if (spip->txbuf == NULL) {
    return DUMMY;
  }
  switch (spip->fsize) {
  case 1U:
    return spip->txbuf[i];
  case 2U:
    return ((const uint16_t *)(const void *)spip->txbuf)[i];
  default:
    return ((const uint32_t *)(const void *)spip->txbuf)[i];
  }
}

static void put_frame(SPIDriver *spip, size_t i, uint32_t v) {

  if (spip->rxbuf == NULL) {
    return;
  }
  switch (spip->fsize) {
  case 1U:
    spip->rxbuf[i] = (uint8_t)v;
    break;
  case 2U:
    ((uint16_t *)(void *)spip->rxbuf)[i] = (uint16_t)v;
    break;
  default:
    ((uint32_t *)(void *)spip->rxbuf)[i] = v;
    break;
  }
}

static void reset_fifos(SSP_TypeDef *ssp) {
  unsigned i;

  ssp->Ctrl |= CTRL_RXFIFORST | CTRL_TXFIFORST;
  for (i = 0U; i < 1000U; i++) {
    if ((ssp->Ctrl & (CTRL_RXFIFORST | CTRL_TXFIFORST)) == 0U) {
      break;
    }
  }
}

/* Feeds the transmit FIFO up to the end of the current command.*/
static void fill_tx(SPIDriver *spip) {
  SSP_TypeDef *ssp = spip->ssp;

  while ((spip->txn < spip->chunk_end) &&
         ((ssp->Status & STATUS_TXFULL) == 0U)) {
    ssp->Data = get_frame(spip, spip->txn);
    spip->txn++;
  }
}

static void drain_rx(SPIDriver *spip) {
  SSP_TypeDef *ssp = spip->ssp;

  while ((ssp->Status & STATUS_RXEMPTY) == 0U) {
    uint32_t v = ssp->Data;
    if (spip->rxn < spip->chunk_end) {
      put_frame(spip, spip->rxn, v);
      spip->rxn++;
    }
  }
}

/* Starts the next command, of up to MAX_CHUNK frames.*/
static void start_chunk(SPIDriver *spip) {
  SSP_TypeDef *ssp = spip->ssp;
  size_t c = spip->n - spip->txn;

  if (c > MAX_CHUNK) {
    c = MAX_CHUNK;
  }
  spip->chunk_end = spip->txn + c;
  reset_fifos(ssp);
  ssp->IntrSt = INT_ALL;
  ssp->TransCtrl = (spip->rx ? TRANSCTRL_MODE_WRRD : TRANSCTRL_MODE_WRONLY) |
                   TRANSCTRL_WRCNT(c) | TRANSCTRL_RDCNT(c);
  fill_tx(spip);
  ssp->IntrEn = INT_END | (spip->rx ? INT_RXFIFO : 0U) |
                (spip->txn < spip->chunk_end ? INT_TXFIFO : 0U);
  ssp->Cmd = 0U;
}

static msg_t start_transfer(SPIDriver *spip, size_t n, const void *txbuf,
                            void *rxbuf, bool rx) {

  osalDbgCheck(n > 0U);
  spip->txbuf = (const uint8_t *)txbuf;
  spip->rxbuf = (uint8_t *)rxbuf;
  spip->n = n;
  spip->txn = 0U;
  spip->rxn = 0U;
  spip->rx = rx;
  start_chunk(spip);
  return HAL_RET_SUCCESS;
}

static void serve_interrupt(SPIDriver *spip) {
  SSP_TypeDef *ssp = spip->ssp;
  uint32_t st = ssp->IntrSt;

  ssp->IntrSt = st;
  if (spip->rx) {
    drain_rx(spip);
  }
  if (spip->txn < spip->chunk_end) {
    fill_tx(spip);
  }
  if (spip->txn >= spip->chunk_end) {
    ssp->IntrEn &= ~INT_TXFIFO;
  }
  if ((st & INT_END) != 0U) {
    if (spip->rx) {
      drain_rx(spip);
    }
    if (spip->txn < spip->n) {
      start_chunk(spip);
    }
    else {
      ssp->IntrEn = 0U;
      __spi_isr_complete_code(spip);
    }
  }
}

static ING916_IRQ_HANDLER(spi_isr) {
  OSAL_IRQ_PROLOGUE();
  serve_interrupt((SPIDriver *)user_data);
  OSAL_IRQ_EPILOGUE();
  return 0U;
}

static void release_pads(SPIDriver *spip) {

  if (spip->sck_pad != ING916_NO_PAD) {
    (void)PINCTRL_SetPadMux(spip->sck_pad, IO_SOURCE_GPIO);
  }
  if (spip->mosi_pad != ING916_NO_PAD) {
    (void)PINCTRL_SetPadMux(spip->mosi_pad, IO_SOURCE_GPIO);
  }
  if (spip->miso_pad != ING916_NO_PAD) {
    (void)PINCTRL_SetPadMux(spip->miso_pad, IO_SOURCE_GPIO);
  }
  /* Inputs disconnected (the call stops at the missing SCK output, after
     routing every input).*/
  (void)PINCTRL_SelSpiPins((spi_port_t)spip->index, IO_NOT_A_PIN,
                           IO_NOT_A_PIN, IO_NOT_A_PIN, IO_NOT_A_PIN,
                           IO_NOT_A_PIN, IO_NOT_A_PIN);
  spip->sck_pad = ING916_NO_PAD;
  spip->mosi_pad = ING916_NO_PAD;
  spip->miso_pad = ING916_NO_PAD;
}

static void init_driver(SPIDriver *spip, unsigned index) {

  spiObjectInit(spip);
  spip->ssp = spis[index].ssp;
  spip->index = (uint8_t)index;
  spip->sck_pad = ING916_NO_PAD;
  spip->mosi_pad = ING916_NO_PAD;
  spip->miso_pad = ING916_NO_PAD;
}

/*===========================================================================*/
/* Driver exported functions.                                                */
/*===========================================================================*/

/**
 * @brief   Low level SPI driver initialization.
 *
 * @notapi
 */
void spi_lld_init(void) {

#if ING916_SPI_USE_SPI0 == TRUE
  init_driver(&SPID1, 0U);
#endif
#if ING916_SPI_USE_SPI1 == TRUE
  init_driver(&SPID2, 1U);
#endif
}

/**
 * @brief   Configures and activates the SPI peripheral.
 *
 * @param[in] spip      pointer to the @p SPIDriver object
 * @return              The operation status.
 *
 * @notapi
 */
/* Everything a started driver holds; the HAL marks the driver stopped after
   a failed start without calling stop, so a failed start uses this too.*/
static void release(SPIDriver *spip) {

  spip->ssp->IntrEn = 0U;
  spip->ssp->IntrSt = INT_ALL;
  ing916IrqUnregister(spis[spip->index].irq);
  release_pads(spip);
  SYSCTRL_SetClkGate(spis[spip->index].gate);
}

msg_t spi_lld_start(SPIDriver *spip) {
  const SPIConfig *cfg = spip->config;
  SSP_TypeDef *ssp = spip->ssp;
  uint32_t bits = cfg->frame_bits == 0U ? 8U : cfg->frame_bits;
  uint32_t clk, div;
  unsigned i;
  int r;

  if ((bits > 32U) || (cfg->mode > 3U) || (cfg->sck_hz == 0U)) {
    if (spip->state == SPI_READY) {
      release(spip);
    }
    return HAL_RET_CONFIG_ERROR;
  }

  if (spip->state == SPI_STOP) {
    SYSCTRL_ClearClkGate(spis[spip->index].gate);
    ing916IrqRegister(spis[spip->index].irq, spi_isr, spip);
  }

  /* Controller reset.*/
  ssp->IntrEn = 0U;
  ssp->Ctrl = CTRL_SPIRST;
  for (i = 0U; i < 1000U; i++) {
    if ((ssp->Ctrl & CTRL_SPIRST) == 0U) {
      break;
    }
  }
  ssp->IntrSt = INT_ALL;

  /* SCK: 24 MHz bypassed, else 24 MHz / ((div + 1) * 2).*/
  SYSCTRL_SelectSpiClk((spi_port_t)spip->index, SYSCTRL_CLK_SLOW);
  clk = SYSCTRL_GetSlowClk();
  if (cfg->sck_hz >= clk) {
    div = TIMING_DIV_BYPASS;
  }
  else {
    div = (clk + (2U * cfg->sck_hz) - 1U) / (2U * cfg->sck_hz);
    div = div == 0U ? 0U : div - 1U;
    if (div > 0xFEU) {
      div = 0xFEU;
    }
  }
  ssp->Timing = (ssp->Timing & ~TIMING_DIV_MASK) | div;

  ssp->TransFmt = TRANSFMT_DATALEN(bits) |
                  ((cfg->mode & 1U) != 0U ? TRANSFMT_CPHA : 0U) |
                  ((cfg->mode & 2U) != 0U ? TRANSFMT_CPOL : 0U) |
                  (cfg->lsb_first ? TRANSFMT_LSB : 0U);
  spip->fsize = bits <= 8U ? 1U : (bits <= 16U ? 2U : 4U);
  spip->depth = (uint8_t)(2U << ((ssp->Config >> 4) & 0xFU));
  if (spip->depth > 128U) {
    spip->depth = 128U;
  }
  /* Interrupts at half the FIFO: RX with at least that many frames, TX
     with at most that many.*/
  ssp->Ctrl = CTRL_RXTHRES(spip->depth / 2U) | CTRL_TXTHRES(spip->depth / 2U);

  /* Pads. The controller samples MISO with its clock input, which has to
     come from the SCK pad (unrouted, nothing is received). The SDK's
     selection routes the clock and MISO inputs, then the SCK output on the
     same pad, and stops at the missing CS output: -2 with an SCK pad, -1
     without one; -1 or -5 before that are the clock or MISO input
     refused.*/
  release_pads(spip);
  spip->miso_pad = cfg->miso_pad;
  spip->sck_pad = cfg->sck_pad;
  spip->mosi_pad = cfg->mosi_pad;
  r = PINCTRL_SelSpiPins((spi_port_t)spip->index, cfg->sck_pad,
                         IO_NOT_A_PIN, IO_NOT_A_PIN, IO_NOT_A_PIN,
                         cfg->miso_pad, IO_NOT_A_PIN);
  if ((r != (cfg->sck_pad != ING916_NO_PAD ? -2 : -1)) ||
      ((cfg->mosi_pad != ING916_NO_PAD) &&
       (PINCTRL_SetPadMux(cfg->mosi_pad, spis[spip->index].mosi_source) != 0))) {
    release(spip);
    return HAL_RET_CONFIG_ERROR;
  }

  return HAL_RET_SUCCESS;
}

/**
 * @brief   Deactivates the SPI peripheral.
 *
 * @param[in] spip      pointer to the @p SPIDriver object
 *
 * @notapi
 */
void spi_lld_stop(SPIDriver *spip) {

  if (spip->state == SPI_READY) {
    release(spip);
  }
}

/**
 * @brief   Ignores data on the SPI bus.
 * @details Sends @p n frames of all ones, ignoring what comes back.
 *
 * @param[in] spip      pointer to the @p SPIDriver object
 * @param[in] n         number of frames to be ignored
 * @return              The operation status.
 *
 * @notapi
 */
msg_t spi_lld_ignore(SPIDriver *spip, size_t n) {

  return start_transfer(spip, n, NULL, NULL, false);
}

/**
 * @brief   Exchanges data on the SPI bus.
 *
 * @param[in] spip      pointer to the @p SPIDriver object
 * @param[in] n         number of frames to be exchanged
 * @param[in] txbuf     the pointer to the transmit buffer
 * @param[out] rxbuf    the pointer to the receive buffer
 * @return              The operation status.
 *
 * @notapi
 */
msg_t spi_lld_exchange(SPIDriver *spip, size_t n,
                       const void *txbuf, void *rxbuf) {

  return start_transfer(spip, n, txbuf, rxbuf, true);
}

/**
 * @brief   Sends data over the SPI bus.
 *
 * @param[in] spip      pointer to the @p SPIDriver object
 * @param[in] n         number of frames to send
 * @param[in] txbuf     the pointer to the transmit buffer
 * @return              The operation status.
 *
 * @notapi
 */
msg_t spi_lld_send(SPIDriver *spip, size_t n, const void *txbuf) {

  return start_transfer(spip, n, txbuf, NULL, false);
}

/**
 * @brief   Receives data from the SPI bus.
 * @details Sends frames of all ones while receiving.
 *
 * @param[in] spip      pointer to the @p SPIDriver object
 * @param[in] n         number of frames to receive
 * @param[out] rxbuf    the pointer to the receive buffer
 * @return              The operation status.
 *
 * @notapi
 */
msg_t spi_lld_receive(SPIDriver *spip, size_t n, void *rxbuf) {

  return start_transfer(spip, n, NULL, rxbuf, true);
}

/**
 * @brief   Aborts the ongoing data transfer.
 *
 * @param[in] spip      pointer to the @p SPIDriver object
 * @param[out] sizep    pointer to the counter of frames not yet
 *                      transferred or @p NULL
 * @return              The operation status.
 *
 * @notapi
 */
msg_t spi_lld_stop_transfer(SPIDriver *spip, size_t *sizep) {
  SSP_TypeDef *ssp = spip->ssp;
  unsigned i;

  ssp->IntrEn = 0U;
  ssp->Ctrl |= CTRL_SPIRST;
  for (i = 0U; i < 1000U; i++) {
    if ((ssp->Ctrl & CTRL_SPIRST) == 0U) {
      break;
    }
  }
  ssp->IntrSt = INT_ALL;
  if (sizep != NULL) {
    *sizep = spip->n - (spip->rx ? spip->rxn : spip->txn);
  }
  return HAL_RET_SUCCESS;
}

/**
 * @brief   Exchanges one frame using a polled wait.
 * @details This synchronous function exchanges one frame using a polled
 *          synchronization method. This function is useful when exchanging
 *          small amount of data on high speed channels, usually in this
 *          situation is much more efficient just wait for completion using
 *          polling than suspending the thread waiting for an interrupt.
 *
 * @param[in] spip      pointer to the @p SPIDriver object
 * @param[in] frame     the data frame to send over the SPI bus
 * @return              The received data frame from the SPI bus.
 *
 * @notapi
 */
uint32_t spi_lld_polled_exchange(SPIDriver *spip, uint32_t frame) {
  SSP_TypeDef *ssp = spip->ssp;

  reset_fifos(ssp);
  ssp->IntrEn = 0U;
  ssp->TransCtrl = TRANSCTRL_MODE_WRRD | TRANSCTRL_WRCNT(1U) |
                   TRANSCTRL_RDCNT(1U);
  ssp->Data = frame;
  ssp->Cmd = 0U;
  while ((ssp->Status & STATUS_RXEMPTY) != 0U) {
  }
  while ((ssp->Status & STATUS_ACTIVE) != 0U) {
  }
  ssp->IntrSt = INT_ALL;
  return ssp->Data;
}

#endif /* HAL_USE_SPI == TRUE */

/** @} */
