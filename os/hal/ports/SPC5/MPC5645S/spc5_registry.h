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
 * @file    MPC5645S/spc5_registry.h
 * @brief   MPC5645S capabilities registry.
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
 * @name    MPC5645S capabilities
 * @{
 */
/* SIUL attributes.*/
#define SPC5_HAS_SIUL                       TRUE
#define SPC5_SIUL_PCTL                      68
#define SPC5_SIUL_NUM_GPIOS                 185
#define SPC5_SIUL_NUM_PADSELS               54
/** @} */

/**
 * @name    ME_PCTL registers indexes
 * @{
 */
#define SPC5_DSPI0_PCTL                     4
#define SPC5_DSPI1_PCTL                     5
#define SPC5_DSPI2_PCTL                     6
#define SPC5_QUADSPI_PCTL                   8
#define SPC5_FLEXCAN0_PCTL                  16
#define SPC5_FLEXCAN1_PCTL                  17
#define SPC5_FLEXCAN2_PCTL                  18
#define SPC5_DMA_MUX_PCTL                   23
#define SPC5_ADC0_PCTL                      32
#define SPC5_RLE_PCTL                       37
#define SPC5_VIU2_PCTL                      41
#define SPC5_DRAMC_PCTL                     42
#define SPC5_I2C0_PCTL                      44
#define SPC5_I2C1_PCTL                      45
#define SPC5_I2C2_PCTL                      46
#define SPC5_I2C3_PCTL                      47
#define SPC5_LINFLEX0_PCTL                  48
#define SPC5_LINFLEX1_PCTL                  49
#define SPC5_LINFLEX2_PCTL                  50
#define SPC5_LINFLEX3_PCTL                  51
#define SPC5_GFX2D_PCTL                     52
#define SPC5_GXG_PCTL                       53
#define SPC5_DCULITE_PCTL                   54
#define SPC5_DCU3_PCTL                      55
#define SPC5_SMC_PCTL                       56
#define SPC5_CAN_SAMPLER_PCTL               60
#define SPC5_SGM_PCTL                       62
#define SPC5_TCON_PCTL                      63
#define SPC5_CFLASH0_PCTL                   66
#define SPC5_EMIOS0_PCTL                    72
#define SPC5_EMIOS1_PCTL                    73
#define SPC5_RTC_API_PCTL                   91
#define SPC5_PIT_PCTL                       92
#define SPC5_CMU0_PCTL                      104
/** @} */

#endif /* SPC5_REGISTRY_H */

/** @} */
