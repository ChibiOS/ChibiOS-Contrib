/*
    ChibiOS - Copyright (C) 2006..2016 Giovanni Di Sirio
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
 * @file    ES32_registry.h
 * @brief   capabilities registry.
 *
 * @addtogroup HAL
 * @{
 */

#ifndef ES32_REGISTRY_H
#define ES32_REGISTRY_H

/**
 * @brief   Sub-family identifier.
 */

/*===========================================================================*/
/* Platform capabilities.                                                    */
/*===========================================================================*/

/**
 * @brief   Maximum system and core clock (f_SYS) frequency.
 */
#define ES32_SYSCLK_MAX         72000000L

/**
 * @brief   Maximum bus clock (f_BUS) frequency.
 */
#define ES32_BUSCLK_MAX         72000000L

/**
 * @brief   Maximum flash clock (f_FLASH) frequency.
 */
#define ES32_FLASHCLK_MAX       72000000L

#endif /* ES32_REGISTRY_H */

/** @} */
