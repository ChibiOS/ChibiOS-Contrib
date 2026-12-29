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

#ifndef MCUCONF_H
#define MCUCONF_H

#define ING916_MCUCONF

/* Platform IRQ used by the port to request a reschedule from the platform's
   own interrupt handlers. The PDM (microphone) block is unused on keyboards.*/
#define ING916_RESCHEDULE_IRQ               PLATFORM_CB_IRQ_PDM

/* USB driver.*/
#define ING916_USB_USE_USB1                 TRUE

/* Drivers under test (haltest).*/
#define ING916_GPT_USE_TMR0                 TRUE
#define ING916_GPT_USE_TMR1                 TRUE
#define ING916_GPT_USE_TMR2                 TRUE
#define ING916_WDG_USE_WDT                  TRUE
#define ING916_ADC_USE_SADC                 TRUE
#define ING916_SERIAL_USE_UART0             TRUE
#define ING916_SERIAL_USE_UART1             TRUE
#define ING916_SPI_USE_SPI0                 TRUE
#define ING916_SPI_USE_SPI1                 TRUE
#define ING916_I2C_USE_I2C0                 TRUE
#define ING916_I2C_USE_I2C1                 TRUE
#define ING916_PWM_USE_PWM0                 TRUE
#define ING916_PWM_USE_PWM1                 TRUE
#define ING916_PWM_USE_PWM2                 TRUE

#endif /* MCUCONF_H */
