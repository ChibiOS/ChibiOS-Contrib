/*
    Copyright (C) 2020 Yaotian Feng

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
 * @file    hal_serial_lld.c
 * @brief   ES32 serial subsystem low level driver source.
 *
 * @addtogroup SERIAL
 * @{
 */

#include "hal.h"

#if (HAL_USE_SERIAL == TRUE) || defined(__DOXYGEN__)

/*===========================================================================*/
/* Driver local definitions.                                                 */
/*===========================================================================*/

/*===========================================================================*/
/* Driver exported variables.                                                */
/*===========================================================================*/

/** @brief UART serial driver identifier.*/
#if ES32_SERIAL_USE_UART1 || defined(__DOXYGEN__)
SerialDriver SD1;
#endif
#if ES32_SERIAL_USE_UART2 || defined(__DOXYGEN__)
SerialDriver SD2;
#endif
#if ES32_SERIAL_USE_UART3 || defined(__DOXYGEN__)
SerialDriver SD3;
#endif
#if ES32_SERIAL_USE_UART4 || defined(__DOXYGEN__)
SerialDriver SD4;
#endif

/*===========================================================================*/
/* Driver local variables and types.                                         */
/*===========================================================================*/

/**
 * @brief   Driver default configuration.
 */
static const SerialConfig default_config = {SERIAL_DEFAULT_BITRATE};

/*===========================================================================*/
/* Driver local functions.                                                   */
/*===========================================================================*/

/**
 * @brief   Common IRQ handler.
 */
static void sd_lld_serve_interrupt(SerialDriver *sdp) {
  UART_TypeDef *u = sdp->usart;
  uint32_t flags = u->IFM;

  u->ICR = flags;

  osalSysLockFromISR();
  while ((u->STAT & UART_STAT_RFNEMPTY) != 0U) {
    sdIncomingDataI(sdp, (uint8_t)u->RXDATA);
  }

  if ((flags & UART_IFM_TFEMPTY) != 0U) {
    msg_t b = oqGetI(&sdp->oqueue);
    if (b < MSG_OK) {
      chnAddFlagsI(sdp, CHN_OUTPUT_EMPTY);
      u->IDR = UART_IDR_TFEMPTY;
    }
    else {
      u->TXDATA = (uint32_t)b;
    }
  }
  osalSysUnlockFromISR();
}

/**
 * @brief   Output queue notification, starts the transmission.
 */
static void sd_lld_notify(io_queue_t *qp) {
  SerialDriver *sdp = (SerialDriver *)qp->q_link;
  UART_TypeDef *u = sdp->usart;

  /* The interrupt fires on the empty transition, so an idle transmitter needs
     a first byte.*/
  if (((u->IVS & UART_IVS_TFEMPTY) == 0U) &&
      ((u->STAT & UART_STAT_TFEMPTY) != 0U)) {
    msg_t b = oqGetI(&sdp->oqueue);
    if (b >= MSG_OK) {
      u->ICR = UART_ICR_TFEMPTY;
      u->IER = UART_IER_TFEMPTY;
      u->TXDATA = (uint32_t)b;
    }
  }
}

/*===========================================================================*/
/* Driver interrupt handlers.                                                */
/*===========================================================================*/

#if ES32_SERIAL_USE_UART1 || defined(__DOXYGEN__)
OSAL_IRQ_HANDLER(VectorAC) {
  OSAL_IRQ_PROLOGUE();
  sd_lld_serve_interrupt(&SD1);
  OSAL_IRQ_EPILOGUE();
}
#endif

#if ES32_SERIAL_USE_UART2 || defined(__DOXYGEN__)
OSAL_IRQ_HANDLER(VectorB0) {
  OSAL_IRQ_PROLOGUE();
  sd_lld_serve_interrupt(&SD2);
  OSAL_IRQ_EPILOGUE();
}
#endif

#if ES32_SERIAL_USE_UART3 || defined(__DOXYGEN__)
OSAL_IRQ_HANDLER(VectorB4) {
  OSAL_IRQ_PROLOGUE();
  sd_lld_serve_interrupt(&SD3);
  OSAL_IRQ_EPILOGUE();
}
#endif

#if ES32_SERIAL_USE_UART4 || defined(__DOXYGEN__)
OSAL_IRQ_HANDLER(VectorB8) {
  OSAL_IRQ_PROLOGUE();
  sd_lld_serve_interrupt(&SD4);
  OSAL_IRQ_EPILOGUE();
}
#endif

/*===========================================================================*/
/* Driver exported functions.                                                */
/*===========================================================================*/

/**
 * @brief   Low level serial driver initialization.
 *
 * @notapi
 */
void sd_lld_init(void) {

#if ES32_SERIAL_USE_UART1
  sdObjectInit(&SD1, NULL, sd_lld_notify);
  SD1.usart = UART1;
#endif

#if ES32_SERIAL_USE_UART2
  sdObjectInit(&SD2, NULL, sd_lld_notify);
  SD2.usart = UART2;
#endif

#if ES32_SERIAL_USE_UART3
  sdObjectInit(&SD3, NULL, sd_lld_notify);
  SD3.usart = UART3;
#endif

#if ES32_SERIAL_USE_UART4
  sdObjectInit(&SD4, NULL, sd_lld_notify);
  SD4.usart = UART4;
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
  md_uart_init_typedef init = {
    MD_UART_BAUDRATE_115200,
    MD_UART_LCON_LSB_FIRST,
    MD_UART_LCON_PS_NONE,
    MD_UART_LCON_STOP_1,
    MD_UART_LCON_DLS_8,
  };

  if (config == NULL) {
    config = &default_config;
  }

  if (sdp->state == SD_STOP) {
#if ES32_SERIAL_USE_UART1
    if (sdp == &SD1) {
      md_rcu_enable_uart1(RCU);
      nvicEnableVector(UART1_IRQn, ES32_SERIAL_UART1_PRIORITY);
    }
#endif
#if ES32_SERIAL_USE_UART2
    if (sdp == &SD2) {
      md_rcu_enable_uart2(RCU);
      nvicEnableVector(UART2_IRQn, ES32_SERIAL_UART2_PRIORITY);
    }
#endif
#if ES32_SERIAL_USE_UART3
    if (sdp == &SD3) {
      md_rcu_enable_uart3(RCU);
      nvicEnableVector(UART3_AES_IRQn, ES32_SERIAL_UART3_PRIORITY);
    }
#endif
#if ES32_SERIAL_USE_UART4
    if (sdp == &SD4) {
      md_rcu_enable_uart4(RCU);
      nvicEnableVector(UART4_KBCU_IRQn, ES32_SERIAL_UART4_PRIORITY);
    }
#endif
  }

  init.BaudRate = config->speed;
  md_uart_init(sdp->usart, &init);
  sdp->usart->IER = UART_IER_RFNEMPTY;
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

  if (sdp->state == SD_READY) {
    sdp->usart->IDR = UART_IDR_RFNEMPTY | UART_IDR_TFEMPTY;
#if ES32_SERIAL_USE_UART1
    if (sdp == &SD1) {
      nvicDisableVector(UART1_IRQn);
      md_rcu_disable_uart1(RCU);
    }
#endif
#if ES32_SERIAL_USE_UART2
    if (sdp == &SD2) {
      nvicDisableVector(UART2_IRQn);
      md_rcu_disable_uart2(RCU);
    }
#endif
#if ES32_SERIAL_USE_UART3
    if (sdp == &SD3) {
      nvicDisableVector(UART3_AES_IRQn);
      md_rcu_disable_uart3(RCU);
    }
#endif
#if ES32_SERIAL_USE_UART4
    if (sdp == &SD4) {
      nvicDisableVector(UART4_KBCU_IRQn);
      md_rcu_disable_uart4(RCU);
    }
#endif
  }
}

#endif /* HAL_USE_SERIAL == TRUE */

/** @} */
