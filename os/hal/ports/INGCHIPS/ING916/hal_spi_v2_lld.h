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
 * @file    ING916/hal_spi_v2_lld.h
 * @brief   ING916 SPI low level driver header.
 * @details SPID1 is the AHB SPI controller (SPI0), SPID2 the APB one
 *          (SPI1); both are Andes ATCSPI200 controllers, used as masters.
 *          SCK runs from the 24 MHz oscillator: 24 MHz, or 12 MHz divided
 *          by 1 to 255. Frames are 1 to 32 bits (bytes for up to 8,
 *          halfwords up to 16, words above). Transfers are interrupt driven
 *          through the FIFOs. SCK, MOSI and MISO go on the pads
 *          SPIConfig names, among those the pin controller allows for
 *          them (spiStart() fails with another). Reception needs the
 *          SCK pad: the controller samples MISO with its clock input,
 *          which the driver routes from that pad. Chip select is a PAL
 *          line (spiSelect()), not the controller's.
 *
 * @addtogroup SPI
 * @{
 */

#ifndef HAL_SPI_V2_LLD_H
#define HAL_SPI_V2_LLD_H

#if (HAL_USE_SPI == TRUE) || defined(__DOXYGEN__)

/*===========================================================================*/
/* Driver constants.                                                         */
/*===========================================================================*/

/**
 * @brief   Circular mode support flag.
 */
#define SPI_SUPPORTS_CIRCULAR               FALSE

/**
 * @brief   Slave mode support flag.
 */
#define SPI_SUPPORTS_SLAVE_MODE             FALSE

/**
 * @name    SPIConfig.mode values (clock polarity and phase)
 * @{
 */
#define ING916_SPI_MODE0                    0U
#define ING916_SPI_MODE1                    1U
#define ING916_SPI_MODE2                    2U
#define ING916_SPI_MODE3                    3U
/** @} */

/*===========================================================================*/
/* Driver pre-compile time settings.                                         */
/*===========================================================================*/

/**
 * @name    Configuration options
 * @{
 */
/**
 * @brief   SPID1 (AHB SPI0) enable switch.
 */
#if !defined(ING916_SPI_USE_SPI0) || defined(__DOXYGEN__)
#define ING916_SPI_USE_SPI0                 FALSE
#endif

/**
 * @brief   SPID2 (APB SPI1) enable switch.
 */
#if !defined(ING916_SPI_USE_SPI1) || defined(__DOXYGEN__)
#define ING916_SPI_USE_SPI1                 FALSE
#endif
/** @} */

/*===========================================================================*/
/* Derived constants and error checks.                                       */
/*===========================================================================*/

#if (ING916_SPI_USE_SPI0 == FALSE) && (ING916_SPI_USE_SPI1 == FALSE)
#error "SPI driver activated but no SPI peripheral assigned"
#endif

/*===========================================================================*/
/* Driver data structures and types.                                         */
/*===========================================================================*/

/**
 * @brief   Low level fields of the SPI driver structure.
 */
#define spi_lld_driver_fields                                               \
  /* Controller registers.*/                                                \
  SSP_TypeDef               *ssp;                                           \
  /* Controller index, 0 or 1.*/                                            \
  uint8_t                   index;                                          \
  /* Bytes per frame in the buffers: 1, 2 or 4.*/                           \
  uint8_t                   fsize;                                          \
  /* FIFO depth in frames.*/                                                \
  uint8_t                   depth;                                          \
  /* Transfer in progress: buffers (NULL: dummy/discarded), frames in      \
     total, sent and received so far, and in the current command.*/        \
  const uint8_t             *txbuf;                                         \
  uint8_t                   *rxbuf;                                         \
  size_t                    n;                                              \
  size_t                    txn;                                            \
  size_t                    rxn;                                            \
  size_t                    chunk_end;                                      \
  bool                      rx;                                             \
  /* Pads in use, for stop.*/                                               \
  uint8_t                   sck_pad;                                        \
  uint8_t                   mosi_pad;                                       \
  uint8_t                   miso_pad;

/**
 * @brief   Low level fields of the SPI configuration structure.
 */
#define spi_lld_config_fields                                               \
  /* Highest SCK frequency wanted, in Hz: the driver picks the fastest     \
     available rate not above it.*/                                         \
  uint32_t                  sck_hz;                                         \
  /* Clock polarity and phase, ING916_SPI_MODE0..3.*/                       \
  uint8_t                   mode;                                           \
  /* Frame size in bits, 1 to 32; 0 means 8.*/                              \
  uint8_t                   frame_bits;                                     \
  /* Least significant bit first.*/                                         \
  bool                      lsb_first;                                      \
  /* Pads, ING916_NO_PAD for none.*/                                        \
  uint8_t                   sck_pad;                                        \
  uint8_t                   mosi_pad;                                       \
  uint8_t                   miso_pad;

/*===========================================================================*/
/* Driver macros.                                                            */
/*===========================================================================*/

/*===========================================================================*/
/* External declarations.                                                    */
/*===========================================================================*/

#if (ING916_SPI_USE_SPI0 == TRUE) && !defined(__DOXYGEN__)
extern SPIDriver SPID1;
#endif

#if (ING916_SPI_USE_SPI1 == TRUE) && !defined(__DOXYGEN__)
extern SPIDriver SPID2;
#endif

#ifdef __cplusplus
extern "C" {
#endif
  void spi_lld_init(void);
  msg_t spi_lld_start(SPIDriver *spip);
  void spi_lld_stop(SPIDriver *spip);
  msg_t spi_lld_ignore(SPIDriver *spip, size_t n);
  msg_t spi_lld_exchange(SPIDriver *spip, size_t n,
                         const void *txbuf, void *rxbuf);
  msg_t spi_lld_send(SPIDriver *spip, size_t n, const void *txbuf);
  msg_t spi_lld_receive(SPIDriver *spip, size_t n, void *rxbuf);
  msg_t spi_lld_stop_transfer(SPIDriver *spip, size_t *sizep);
  uint32_t spi_lld_polled_exchange(SPIDriver *spip, uint32_t frame);
#ifdef __cplusplus
}
#endif

#endif /* HAL_USE_SPI == TRUE */

#endif /* HAL_SPI_V2_LLD_H */

/** @} */
