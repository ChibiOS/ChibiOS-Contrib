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
 * @file    ING916/hal_i2c_lld.c
 * @brief   ING916 I2C low level driver code.
 * @details Register use (ATCIIC100, ingsoc.h I2C_TypeDef, the SDK's
 *          peripheral_i2c.c for the ING916): Setup enables the controller
 *          as master and holds the SCL timing, scaled by TPM; a write of
 *          Cmd = 1 runs the phases Ctrl selects (start, address, data,
 *          stop) for Ctrl's byte count (0 means 256); Status carries the
 *          interrupt flags (write 1 to clear), the last ACK and the FIFO
 *          state. A phase that ends with bytes left over had its address
 *          (or a written byte) not acknowledged.
 *
 * @addtogroup I2C
 * @{
 */

#include "hal.h"

#if (HAL_USE_I2C == TRUE) || defined(__DOXYGEN__)

#include "peripheral_pinctrl.h"

/*===========================================================================*/
/* Driver local definitions.                                                 */
/*===========================================================================*/

#define ST_FIFO_EMPTY               (1U << 0)
#define ST_FIFO_FULL                (1U << 1)
#define ST_ARB_LOSE                 (1U << 4)
#define ST_CMPL                     (1U << 9)
#define ST_ACK                      (1U << 10)
#define ST_INT_FLAGS                0x3F8U

#define CTRL_DIR_READ               (1U << 8)
#define CTRL_PHASE_STOP             (1U << 9)
#define CTRL_PHASE_DATA             (1U << 10)
#define CTRL_PHASE_ADDR             (1U << 11)
#define CTRL_PHASE_START            (1U << 12)
#define CTRL_CNT_MASK               0xFFU

#define CMD_ISSUE                   1U
#define CMD_CLEAR_FIFO              4U
#define CMD_RESET                   5U

#define SETUP_EN                    (1U << 0)
#define SETUP_MASTER                (1U << 2)
#define SETUP_SCLHI(n)              ((uint32_t)(n) << 4)
#define SETUP_SCLRATIO              (1U << 13)
#define SETUP_HDDAT(n)              ((uint32_t)(n) << 16)
#define SETUP_SP(n)                 ((uint32_t)(n) << 21)
#define SETUP_SUDAT(n)              ((uint32_t)(n) << 24)

/* Spike suppression and data hold/setup times, in TPM units, as the
   SDK's presets use them.*/
#define T_SP                        1U
#define T_HDDAT                     5U
#define T_SUDAT                     5U

/*===========================================================================*/
/* Driver exported variables.                                                */
/*===========================================================================*/

#if (ING916_I2C_USE_I2C0 == TRUE) || defined(__DOXYGEN__)
I2CDriver I2CD1;
#endif

#if (ING916_I2C_USE_I2C1 == TRUE) || defined(__DOXYGEN__)
I2CDriver I2CD2;
#endif

/*===========================================================================*/
/* Driver local variables and types.                                         */
/*===========================================================================*/

static const struct {
  I2C_TypeDef                   *i2c;
  SYSCTRL_Item                  gate;
  platform_irq_callback_type_t  irq;
} i2cs[2] = {
  {APB_I2C0, SYSCTRL_ITEM_APB_I2C0, PLATFORM_CB_IRQ_I2C0},
  {APB_I2C1, SYSCTRL_ITEM_APB_I2C1, PLATFORM_CB_IRQ_I2C1}
};

/*===========================================================================*/
/* Driver local functions.                                                   */
/*===========================================================================*/

/* SCL timing for the highest rate not above f (SCL high and low periods
   in APB clocks: 2 + (2 + T_SP + SCLHi) * (TPM + 1) high, the same with
   SCLHi doubled low when the ratio bit is set, used above 100 kHz).*/
static void set_timing(I2C_TypeDef *i2c, uint32_t f) {
  uint32_t pclk = SYSCTRL_GetPClk();
  uint32_t ratio = f > 100000U ? 1U : 0U;
  uint32_t period, tpm, hi = 0U;

  if (f == 0U) {
    f = 100000U;
  }
  period = (pclk + f - 1U) / f;
  for (tpm = 0U; tpm < 32U; tpm++) {
    uint32_t units = (period > 4U ? period - 4U : 0U);
    uint32_t base = 4U + 2U * T_SP;
    units = (units + tpm) / (tpm + 1U);
    hi = units > base ? (units - base + (1U + ratio)) / (2U + ratio) : 1U;
    if (hi <= 0x1FFU) {
      break;
    }
  }
  if (hi > 0x1FFU) {
    hi = 0x1FFU;
  }
  i2c->TPM = tpm;
  i2c->Setup = SETUP_EN | SETUP_MASTER | SETUP_SCLHI(hi) |
               (ratio != 0U ? SETUP_SCLRATIO : 0U) | SETUP_HDDAT(T_HDDAT) |
               SETUP_SP(T_SP) | SETUP_SUDAT(T_SUDAT);
}

static void fill_tx(I2CDriver *i2cp) {
  I2C_TypeDef *i2c = i2cp->i2c;

  while ((i2cp->txi < i2cp->txbytes) && ((i2c->Status & ST_FIFO_FULL) == 0U)) {
    i2c->Data = i2cp->txbuf[i2cp->txi];
    i2cp->txi++;
  }
  if (i2cp->txi >= i2cp->txbytes) {
    i2c->IntEn &= ~ST_FIFO_EMPTY;
  }
}

static void drain_rx(I2CDriver *i2cp) {
  I2C_TypeDef *i2c = i2cp->i2c;

  while ((i2c->Status & ST_FIFO_EMPTY) == 0U) {
    uint8_t b = (uint8_t)i2c->Data;
    if (i2cp->rxi < i2cp->rxbytes) {
      i2cp->rxbuf[i2cp->rxi] = b;
      i2cp->rxi++;
    }
  }
}

/* Starts the write phase (ending without stop when a read follows) or the
   read phase.*/
static void start_phase(I2CDriver *i2cp, bool reading) {
  I2C_TypeDef *i2c = i2cp->i2c;
  size_t n = reading ? i2cp->rxbytes : i2cp->txbytes;
  uint32_t ctrl = CTRL_PHASE_START | CTRL_PHASE_ADDR | CTRL_PHASE_DATA |
                  ((uint32_t)n & CTRL_CNT_MASK);

  if (reading) {
    ctrl |= CTRL_DIR_READ | CTRL_PHASE_STOP;
  }
  else if (i2cp->rxbytes == 0U) {
    ctrl |= CTRL_PHASE_STOP;
  }
  i2cp->reading = reading;
  i2c->IntEn = 0U;
  i2c->Cmd = CMD_CLEAR_FIFO;
  i2c->Status = ST_INT_FLAGS;
  i2c->Addr = i2cp->addr;
  i2c->Ctrl = ctrl;
  if (reading) {
    i2c->IntEn = ST_CMPL | ST_ARB_LOSE | ST_FIFO_FULL;
  }
  else {
    i2c->IntEn = ST_CMPL | ST_ARB_LOSE | ST_FIFO_EMPTY;
    fill_tx(i2cp);
  }
  i2c->Cmd = CMD_ISSUE;
}

static void finish(I2CDriver *i2cp, bool error) {

  i2cp->i2c->IntEn = 0U;
  if (error) {
    _i2c_wakeup_error_isr(i2cp);
  }
  else {
    _i2c_wakeup_isr(i2cp);
  }
}

static void serve_interrupt(I2CDriver *i2cp) {
  I2C_TypeDef *i2c = i2cp->i2c;
  uint32_t st = i2c->Status;

  i2c->Status = st & ST_INT_FLAGS;
  if ((st & ST_ARB_LOSE) != 0U) {
    i2cp->errors |= I2C_ARBITRATION_LOST;
    i2c->Cmd = CMD_RESET;
    finish(i2cp, true);
    return;
  }
  if (i2cp->reading) {
    drain_rx(i2cp);
  }
  else {
    fill_tx(i2cp);
  }
  if ((st & ST_CMPL) == 0U) {
    return;
  }

  if (i2cp->reading) {
    if (i2cp->rxi < i2cp->rxbytes) {
      /* Address not acknowledged.*/
      i2cp->errors |= I2C_ACK_FAILURE;
      finish(i2cp, true);
    }
    else {
      finish(i2cp, false);
    }
    return;
  }
  /* Write phase: every byte sent and the last one acknowledged.*/
  if (((i2c->Ctrl & CTRL_CNT_MASK) != 0U) || ((st & ST_ACK) == 0U)) {
    i2cp->errors |= I2C_ACK_FAILURE;
    if (i2cp->rxbytes != 0U) {
      /* No stop was sent: the reset releases the bus.*/
      i2c->Cmd = CMD_RESET;
      set_timing(i2c, i2cp->config->clock_speed);
    }
    finish(i2cp, true);
  }
  else if (i2cp->rxbytes != 0U) {
    start_phase(i2cp, true);
  }
  else {
    finish(i2cp, false);
  }
}

static ING916_IRQ_HANDLER(i2c_isr) {
  OSAL_IRQ_PROLOGUE();
  serve_interrupt((I2CDriver *)user_data);
  OSAL_IRQ_EPILOGUE();
  return 0U;
}

static msg_t run(I2CDriver *i2cp, i2caddr_t addr, const uint8_t *txbuf,
                 size_t txbytes, uint8_t *rxbuf, size_t rxbytes,
                 sysinterval_t timeout) {
  msg_t msg;

  osalDbgCheck((addr < 0x80U) && (txbytes <= ING916_I2C_MAX_PHASE) &&
               (rxbytes <= ING916_I2C_MAX_PHASE));
  i2cp->addr = addr;
  i2cp->txbuf = txbuf;
  i2cp->txbytes = txbytes;
  i2cp->txi = 0U;
  i2cp->rxbuf = rxbuf;
  i2cp->rxbytes = rxbytes;
  i2cp->rxi = 0U;
  start_phase(i2cp, txbytes == 0U);
  msg = osalThreadSuspendTimeoutS(&i2cp->thread, timeout);
  if (msg == MSG_TIMEOUT) {
    i2cp->i2c->IntEn = 0U;
    i2cp->i2c->Cmd = CMD_RESET;
  }
  return msg;
}

static void init_driver(I2CDriver *i2cp, unsigned index) {

  i2cObjectInit(i2cp);
  i2cp->thread = NULL;
  i2cp->i2c = i2cs[index].i2c;
  i2cp->index = (uint8_t)index;
  i2cp->scl_pad = ING916_NO_PAD;
  i2cp->sda_pad = ING916_NO_PAD;
}

static void release_pads(I2CDriver *i2cp) {

  (void)PINCTRL_SelI2cIn((i2c_port_t)i2cp->index, IO_NOT_A_PIN, IO_NOT_A_PIN);
  if (i2cp->scl_pad != ING916_NO_PAD) {
    (void)PINCTRL_SetPadMux(i2cp->scl_pad, IO_SOURCE_GPIO);
    (void)PINCTRL_Pull(i2cp->scl_pad, PINCTRL_PULL_DISABLE);
  }
  if (i2cp->sda_pad != ING916_NO_PAD) {
    (void)PINCTRL_SetPadMux(i2cp->sda_pad, IO_SOURCE_GPIO);
    (void)PINCTRL_Pull(i2cp->sda_pad, PINCTRL_PULL_DISABLE);
  }
  i2cp->scl_pad = ING916_NO_PAD;
  i2cp->sda_pad = ING916_NO_PAD;
}

/*===========================================================================*/
/* Driver exported functions.                                                */
/*===========================================================================*/

/**
 * @brief   Low level I2C driver initialization.
 *
 * @notapi
 */
void i2c_lld_init(void) {

#if ING916_I2C_USE_I2C0 == TRUE
  init_driver(&I2CD1, 0U);
#endif
#if ING916_I2C_USE_I2C1 == TRUE
  init_driver(&I2CD2, 1U);
#endif
}

/**
 * @brief   Configures and activates the I2C peripheral.
 *
 * @param[in] i2cp      pointer to the @p I2CDriver object
 *
 * @notapi
 */
void i2c_lld_start(I2CDriver *i2cp) {
  I2C_TypeDef *i2c = i2cp->i2c;
  int r;

  if (i2cp->state == I2C_STOP) {
    SYSCTRL_ClearClkGate(i2cs[i2cp->index].gate);
    ing916IrqRegister(i2cs[i2cp->index].irq, i2c_isr, i2cp);
  }
  i2c->IntEn = 0U;
  i2c->Cmd = CMD_RESET;
  i2c->Status = ST_INT_FLAGS;
  set_timing(i2c, i2cp->config->clock_speed);

  /* SCL and SDA, in and out, pulled up.*/
  release_pads(i2cp);
  r = PINCTRL_SelI2cIn((i2c_port_t)i2cp->index, i2cp->config->scl_pad,
                       i2cp->config->sda_pad);
  osalDbgAssert(r == 0, "pads cannot be I2C SCL and SDA");
  (void)r;
  i2cp->scl_pad = i2cp->config->scl_pad;
  i2cp->sda_pad = i2cp->config->sda_pad;
}

/**
 * @brief   Deactivates the I2C peripheral.
 *
 * @param[in] i2cp      pointer to the @p I2CDriver object
 *
 * @notapi
 */
void i2c_lld_stop(I2CDriver *i2cp) {
  I2C_TypeDef *i2c = i2cp->i2c;

  if (i2cp->state != I2C_STOP) {
    i2c->IntEn = 0U;
    i2c->Cmd = CMD_RESET;
    i2c->Setup = 0U;
    i2c->Status = ST_INT_FLAGS;
    ing916IrqUnregister(i2cs[i2cp->index].irq);
    release_pads(i2cp);
    SYSCTRL_SetClkGate(i2cs[i2cp->index].gate);
  }
}

/**
 * @brief   Receives data via the I2C bus as master.
 *
 * @param[in] i2cp      pointer to the @p I2CDriver object
 * @param[in] addr      slave device address
 * @param[out] rxbuf    pointer to the receive buffer
 * @param[in] rxbytes   number of bytes to be received
 * @param[in] timeout   the number of ticks before the operation timeouts,
 *                      the following special values are allowed:
 *                      - @a TIME_INFINITE no timeout.
 *                      .
 * @return              The operation status.
 * @retval MSG_OK       if the function succeeded.
 * @retval MSG_RESET    if one or more I2C errors occurred, the errors can
 *                      be retrieved using @p i2cGetErrors().
 * @retval MSG_TIMEOUT  if a timeout occurred before operation end. <b>After a
 *                      timeout the driver must be stopped and restarted
 *                      because the bus is in an uncertain state</b>.
 *
 * @notapi
 */
msg_t i2c_lld_master_receive_timeout(I2CDriver *i2cp, i2caddr_t addr,
                                     uint8_t *rxbuf, size_t rxbytes,
                                     sysinterval_t timeout) {

  return run(i2cp, addr, NULL, 0U, rxbuf, rxbytes, timeout);
}

/**
 * @brief   Transmits data via the I2C bus as master.
 *
 * @param[in] i2cp      pointer to the @p I2CDriver object
 * @param[in] addr      slave device address
 * @param[in] txbuf     pointer to the transmit buffer
 * @param[in] txbytes   number of bytes to be transmitted
 * @param[out] rxbuf    pointer to the receive buffer
 * @param[in] rxbytes   number of bytes to be received
 * @param[in] timeout   the number of ticks before the operation timeouts,
 *                      the following special values are allowed:
 *                      - @a TIME_INFINITE no timeout.
 *                      .
 * @return              The operation status.
 * @retval MSG_OK       if the function succeeded.
 * @retval MSG_RESET    if one or more I2C errors occurred, the errors can
 *                      be retrieved using @p i2cGetErrors().
 * @retval MSG_TIMEOUT  if a timeout occurred before operation end. <b>After a
 *                      timeout the driver must be stopped and restarted
 *                      because the bus is in an uncertain state</b>.
 *
 * @notapi
 */
msg_t i2c_lld_master_transmit_timeout(I2CDriver *i2cp, i2caddr_t addr,
                                      const uint8_t *txbuf, size_t txbytes,
                                      uint8_t *rxbuf, size_t rxbytes,
                                      sysinterval_t timeout) {

  return run(i2cp, addr, txbuf, txbytes, rxbuf, rxbytes, timeout);
}

#endif /* HAL_USE_I2C == TRUE */

/** @} */
