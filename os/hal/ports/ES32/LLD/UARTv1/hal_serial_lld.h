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
 * @file    hal_serial_lld.h
 * @brief   PLATFORM serial subsystem low level driver header.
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

/*===========================================================================*/
/* Driver pre-compile time settings.                                         */
/*===========================================================================*/

/**
 * @name    PLATFORM configuration options
 * @{
 */
/**
 * @brief   UART1 driver enable switch.
 */
#if !defined(ES32_SERIAL_USE_UART1) || defined(__DOXYGEN__)
#define ES32_SERIAL_USE_UART1              FALSE
#endif

/**
 * @brief   UART1 interrupt priority level setting.
 */
#if !defined(ES32_SERIAL_UART1_PRIORITY) || defined(__DOXYGEN__)
#define ES32_SERIAL_UART1_PRIORITY         3
#endif

/**
 * @brief   UART2 driver enable switch.
 */
#if !defined(ES32_SERIAL_USE_UART2) || defined(__DOXYGEN__)
#define ES32_SERIAL_USE_UART2              FALSE
#endif

/**
 * @brief   UART2 interrupt priority level setting.
 */
#if !defined(ES32_SERIAL_UART2_PRIORITY) || defined(__DOXYGEN__)
#define ES32_SERIAL_UART2_PRIORITY         3
#endif

/**
 * @brief   UART3 driver enable switch.
 */
#if !defined(ES32_SERIAL_USE_UART3) || defined(__DOXYGEN__)
#define ES32_SERIAL_USE_UART3              FALSE
#endif

/**
 * @brief   UART3 interrupt priority level setting.
 */
#if !defined(ES32_SERIAL_UART3_PRIORITY) || defined(__DOXYGEN__)
#define ES32_SERIAL_UART3_PRIORITY         3
#endif

/**
 * @brief   UART4 driver enable switch.
 */
#if !defined(ES32_SERIAL_USE_UART4) || defined(__DOXYGEN__)
#define ES32_SERIAL_USE_UART4              FALSE
#endif

/**
 * @brief   UART4 interrupt priority level setting.
 */
#if !defined(ES32_SERIAL_UART4_PRIORITY) || defined(__DOXYGEN__)
#define ES32_SERIAL_UART4_PRIORITY         3
#endif
/** @} */

/*===========================================================================*/
/* Derived constants and error checks.                                       */
/*===========================================================================*/

#if !defined(UART_IER_TFEMPTY)
#error "serial driver not supported on this device"
#endif

#if !ES32_SERIAL_USE_UART1 && !ES32_SERIAL_USE_UART2 &&                     \
    !ES32_SERIAL_USE_UART3 && !ES32_SERIAL_USE_UART4
#error "SERIAL driver activated but no UART peripheral assigned"
#endif

/*===========================================================================*/
/* Driver data structures and types.                                         */
/*===========================================================================*/

/**
 * @brief   PLATFORM Serial Driver configuration structure.
 * @details An instance of this structure must be passed to @p sdStart()
 *          in order to configure and start a serial driver operations.
 * @note    This structure content is architecture dependent, each driver
 *          implementation defines its own version and the custom static
 *          initializers.
 */
typedef struct
{
    /**
     * @brief Bit rate.
     */
    uint32_t                  speed;
    /* End of the mandatory fields.*/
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
    UART_TypeDef             *usart;

/*===========================================================================*/
/* Driver macros.                                                            */
/*===========================================================================*/

/*===========================================================================*/
/* External declarations.                                                    */
/*===========================================================================*/

#if (ES32_SERIAL_USE_UART1 == TRUE) && !defined(__DOXYGEN__)
    extern SerialDriver SD1;
#endif
#if (ES32_SERIAL_USE_UART2 == TRUE) && !defined(__DOXYGEN__)
    extern SerialDriver SD2;
#endif
#if (ES32_SERIAL_USE_UART3 == TRUE) && !defined(__DOXYGEN__)
    extern SerialDriver SD3;
#endif
#if (ES32_SERIAL_USE_UART4 == TRUE) && !defined(__DOXYGEN__)
    extern SerialDriver SD4;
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
