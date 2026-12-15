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
 * @file    ING916/hal_i2c_lld.h
 * @brief   ING916 I2C low level driver header.
 * @details I2CD1 and I2CD2 are I2C0 and I2C1, Andes ATCIIC100 controllers,
 *          used as masters with 7-bit addresses. The SCL rate is derived
 *          from the APB clock. SCL and SDA go on the pads I2CConfig
 *          names, among those the pin controller allows for them (a pad
 *          it refuses is a failed debug check), with the pads' pull-ups
 *          on. Each phase (write, then read after a repeated
 *          start) moves 1 to 256 bytes, interrupt driven through the FIFO.
 *
 * @addtogroup I2C
 * @{
 */

#ifndef HAL_I2C_LLD_H
#define HAL_I2C_LLD_H

#if (HAL_USE_I2C == TRUE) || defined(__DOXYGEN__)

/*===========================================================================*/
/* Driver constants.                                                         */
/*===========================================================================*/

/**
 * @brief   Largest transmit or receive phase, in bytes.
 */
#define ING916_I2C_MAX_PHASE                256U

/*===========================================================================*/
/* Driver pre-compile time settings.                                         */
/*===========================================================================*/

/**
 * @name    Configuration options
 * @{
 */
/**
 * @brief   I2CD1 (I2C0) enable switch.
 */
#if !defined(ING916_I2C_USE_I2C0) || defined(__DOXYGEN__)
#define ING916_I2C_USE_I2C0                 FALSE
#endif

/**
 * @brief   I2CD2 (I2C1) enable switch.
 */
#if !defined(ING916_I2C_USE_I2C1) || defined(__DOXYGEN__)
#define ING916_I2C_USE_I2C1                 FALSE
#endif
/** @} */

/*===========================================================================*/
/* Derived constants and error checks.                                       */
/*===========================================================================*/

#if (ING916_I2C_USE_I2C0 == FALSE) && (ING916_I2C_USE_I2C1 == FALSE)
#error "I2C driver activated but no I2C peripheral assigned"
#endif

/*===========================================================================*/
/* Driver data structures and types.                                         */
/*===========================================================================*/

/**
 * @brief   Type representing an I2C address.
 */
typedef uint16_t i2caddr_t;

/**
 * @brief   Type of I2C driver condition flags.
 */
typedef uint32_t i2cflags_t;

/**
 * @brief   Type of I2C driver configuration structure.
 */
struct hal_i2c_config {
  /**
   * @brief   Highest SCL rate wanted, in Hz (up to 1 MHz).
   */
  uint32_t                  clock_speed;
  /**
   * @brief   SCL pad.
   */
  uint8_t                   scl_pad;
  /**
   * @brief   SDA pad.
   */
  uint8_t                   sda_pad;
};

/**
 * @brief   Type of a structure representing an I2C configuration.
 */
typedef struct hal_i2c_config I2CConfig;

/**
 * @brief   Type of a structure representing an I2C driver.
 */
typedef struct hal_i2c_driver I2CDriver;

/**
 * @brief   Structure representing an I2C driver.
 */
struct hal_i2c_driver {
  /**
   * @brief   Driver state.
   */
  i2cstate_t                state;
  /**
   * @brief   Current configuration data.
   */
  const I2CConfig           *config;
  /**
   * @brief   Error flags.
   */
  i2cflags_t                errors;
#if (I2C_USE_MUTUAL_EXCLUSION == TRUE) || defined(__DOXYGEN__)
  /**
   * @brief   Mutex protecting the bus.
   */
  mutex_t                   mutex;
#endif
#if defined(I2C_DRIVER_EXT_FIELDS)
  I2C_DRIVER_EXT_FIELDS
#endif
  /* End of the mandatory fields.*/
  /**
   * @brief   Thread waiting for the transfer.
   */
  thread_reference_t        thread;
  /**
   * @brief   Controller registers.
   */
  I2C_TypeDef               *i2c;
  /**
   * @brief   Controller index, 0 or 1.
   */
  uint8_t                   index;
  /**
   * @brief   Transfer in progress: address, buffers, sizes and progress.
   */
  i2caddr_t                 addr;
  const uint8_t             *txbuf;
  size_t                    txbytes;
  size_t                    txi;
  uint8_t                   *rxbuf;
  size_t                    rxbytes;
  size_t                    rxi;
  /**
   * @brief   The receive phase is running.
   */
  bool                      reading;
  /**
   * @brief   Pads in use, for stop.
   */
  uint8_t                   scl_pad;
  uint8_t                   sda_pad;
};

/*===========================================================================*/
/* Driver macros.                                                            */
/*===========================================================================*/

/**
 * @brief   Get errors from I2C driver.
 *
 * @param[in] i2cp      pointer to the @p I2CDriver object
 *
 * @notapi
 */
#define i2c_lld_get_errors(i2cp) ((i2cp)->errors)

/*===========================================================================*/
/* External declarations.                                                    */
/*===========================================================================*/

#if (ING916_I2C_USE_I2C0 == TRUE) && !defined(__DOXYGEN__)
extern I2CDriver I2CD1;
#endif

#if (ING916_I2C_USE_I2C1 == TRUE) && !defined(__DOXYGEN__)
extern I2CDriver I2CD2;
#endif

#ifdef __cplusplus
extern "C" {
#endif
  void i2c_lld_init(void);
  void i2c_lld_start(I2CDriver *i2cp);
  void i2c_lld_stop(I2CDriver *i2cp);
  msg_t i2c_lld_master_transmit_timeout(I2CDriver *i2cp, i2caddr_t addr,
                                        const uint8_t *txbuf, size_t txbytes,
                                        uint8_t *rxbuf, size_t rxbytes,
                                        sysinterval_t timeout);
  msg_t i2c_lld_master_receive_timeout(I2CDriver *i2cp, i2caddr_t addr,
                                       uint8_t *rxbuf, size_t rxbytes,
                                       sysinterval_t timeout);
#ifdef __cplusplus
}
#endif

#endif /* HAL_USE_I2C == TRUE */

#endif /* HAL_I2C_LLD_H */

/** @} */
