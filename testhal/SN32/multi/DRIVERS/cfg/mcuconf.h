/*
    ChibiOS - Copyright (C) 2006..2026 Giovanni Di Sirio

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

#ifndef MCUCONF_H
#define MCUCONF_H

#define PLATFORM_MCUCONF

/*
 * SN32F2xx drivers configuration.
 * The instances a family does not have are left disabled.
 *
 * IRQ priorities:
 * 3...0       Lowest...Highest.
 */

/*
 * ST driver system settings.
 */
#define SN32_ST_IRQ_PRIORITY                2
#define SN32_ST_USE_TIMER                   SN32_TIM_CT16B0

/*
 * USB driver system settings.
 */
#define SN32_USB_USE_USB1                   TRUE

/*
 * GPT and PWM driver system settings.
 */
#define SN32_PWM_USE_CT16B1                 TRUE
#if !defined(SN32F290)
#define SN32_GPT_USE_CT16B0                 TRUE
#else
/* CT16B0 is used by the system timer in free running mode.*/
#define SN32_GPT_USE_CT16B2                 TRUE
#define SN32_GPT_USE_CT16B3                 TRUE
#define SN32_GPT_USE_CT16B4                 TRUE
#define SN32_GPT_USE_CT16B5                 TRUE
#endif

/*
 * SPI, I2C and WDG driver system settings.
 */
#if !defined(SN32F240)
#define SN32_SPI_USE_SPI0                   TRUE
#define SN32_I2C_USE_I2C0                   TRUE
#define SN32_WDG_USE_WDT                    TRUE
#endif
#if defined(SN32F240C) || defined(SN32F290)
#define SN32_SPI_USE_SPI1                   TRUE
#define SN32_I2C_USE_I2C1                   TRUE
#endif

/*
 * SERIAL, UART and ADC driver system settings.
 */
#if !defined(SN32F240) && !defined(SN32F260)
#define SN32_SERIAL_USE_UART0               TRUE
#define SN32_UART_USE_UART1                 TRUE
#define SN32_UART_USE_UART2                 TRUE
#define SN32_ADC_USE_ADC1                   TRUE
#endif
#if defined(SN32F290)
#define SN32_SERIAL_USE_UART3               TRUE
#endif

#endif /* MCUCONF_H */
