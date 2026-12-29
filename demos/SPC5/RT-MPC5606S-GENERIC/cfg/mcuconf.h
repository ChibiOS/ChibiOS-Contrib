/*
    ChibiOS - Copyright (C) 2026 Fabien Poussin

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

/*
 * MPC5606S drivers configuration.
 * The following settings override the default settings present in
 * the various device driver implementation headers.
 * Note that the settings for each driver only have effect if the whole
 * driver is enabled in halconf.h.
 *
 * IRQ priorities:
 * 1...15       Lowest...Highest.
 */

#define MPC5606S_MCUCONF

/*
 * HAL driver system settings.
 */
#define SPC5_NO_INIT                        FALSE
#define SPC5_ALLOW_OVERCLOCK                FALSE
#define SPC5_DISABLE_WATCHDOG               TRUE
#define SPC5_FMPLL0_IDF_VALUE               1
#define SPC5_FMPLL0_NDIV_VALUE              64
#define SPC5_FMPLL0_ODF                     SPC5_FMPLL_ODF_DIV8
#define SPC5_FMPLL1_IDF_VALUE               1
#define SPC5_FMPLL1_NDIV_VALUE              48
#define SPC5_FMPLL1_ODF                     SPC5_FMPLL_ODF_DIV8
#define SPC5_XOSCDIV_VALUE                  1
#define SPC5_PERIPHERAL1_CLK_DIV_VALUE      1
#define SPC5_PERIPHERAL2_CLK_DIV_VALUE      1
#define SPC5_PERIPHERAL3_CLK_DIV_VALUE      1
#define SPC5_PIT0_IRQ_PRIORITY              4
#define SPC5_CLOCK_FAILURE_HOOK()           osalSysHalt("clock failure")

#endif /* MCUCONF_H */
