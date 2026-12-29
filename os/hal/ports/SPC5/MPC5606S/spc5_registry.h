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

/**
 * @file    MPC5606S/spc5_registry.h
 * @brief   MPC5606S capabilities registry.
 *
 * @addtogroup HAL
 * @{
 */

#ifndef SPC5_REGISTRY_H
#define SPC5_REGISTRY_H

/*===========================================================================*/
/* Platform capabilities.                                                    */
/*===========================================================================*/

/**
 * @name    MPC5606S capabilities
 * @{
 */
/* SIUL attributes.*/
#define SPC5_HAS_SIUL                       TRUE
#define SPC5_SIUL_PCTL                      68
#define SPC5_SIUL_NUM_GPIOS                 133
#define SPC5_SIUL_NUM_PADSELS               43

/* PIT attributes.*/
#define SPC5_PIT0_HANDLER                   vector59
#define SPC5_PIT0_NUMBER                    59
/** @} */

/**
 * @name    ME_PCTL registers indexes
 * @{
 */
#define SPC5_DSPI0_PCTL                     4
#define SPC5_DSPI1_PCTL                     5
#define SPC5_QUADSPI_PCTL                   10
#define SPC5_FLEXCAN0_PCTL                  16
#define SPC5_FLEXCAN1_PCTL                  17
#define SPC5_DMA_MUX_PCTL                   23
#define SPC5_ADC0_PCTL                      32
#define SPC5_I2C0_PCTL                      44
#define SPC5_I2C1_PCTL                      45
#define SPC5_I2C2_PCTL                      46
#define SPC5_I2C3_PCTL                      47
#define SPC5_LINFLEX0_PCTL                  48
#define SPC5_LINFLEX1_PCTL                  49
#define SPC5_SMC_PCTL                       56
#define SPC5_CAN_SAMPLER_PCTL               60
#define SPC5_LCD_PCTL                       61
#define SPC5_SGL_PCTL                       62
#define SPC5_DCU_PCTL                       63
#define SPC5_EMIOS0_PCTL                    72
#define SPC5_EMIOS1_PCTL                    73
#define SPC5_RTC_API_PCTL                   91
#define SPC5_PIT_PCTL                       92
#define SPC5_CMU0_PCTL                      104
/** @} */

#endif /* SPC5_REGISTRY_H */

/** @} */
