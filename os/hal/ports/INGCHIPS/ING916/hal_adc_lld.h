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
 * @file    ING916/hal_adc_lld.h
 * @brief   ING916 ADC subsystem low level driver header.
 * @details ADCD1 is the SAR ADC (SADC), 14-bit, single-ended inputs 0 to
 *          11 (channel 9 is the internal 1.2 V reference). A conversion
 *          group names its channels as a bit mask; the ADC scans them in
 *          ascending order, so each row of the sample buffer holds the
 *          enabled channels from the lowest up. Samples are corrected with
 *          the chip's factory calibration when it is there
 *          (ing916AdcFactoryReady()); adcING916ToVolts() converts one to
 *          volts.
 *
 *          The driver reads the ADC's FIFO from its interrupt, so fast
 *          scans with a short loop delay cost one interrupt per row.
 *
 * @addtogroup ADC
 * @{
 */

#ifndef HAL_ADC_LLD_H
#define HAL_ADC_LLD_H

#if (HAL_USE_ADC == TRUE) || defined(__DOXYGEN__)

/*===========================================================================*/
/* Driver constants.                                                         */
/*===========================================================================*/

/**
 * @name    Possible ADC failure causes
 * @note    Errors are not currently detected.
 * @{
 */
#define ADC_ERR_DMAFAILURE                  1U
#define ADC_ERR_OVERFLOW                    2U
#define ADC_ERR_AWD                         4U
/** @} */

/**
 * @brief   Number of input channels.
 */
#define ING916_ADC_CHANNELS                 12U

/**
 * @brief   Internal 1.2 V reference channel.
 */
#define ING916_ADC_CH_VREF                  9U

/**
 * @brief   Full scale.
 */
#define ING916_ADC_MAX                      16383U

/*===========================================================================*/
/* Driver pre-compile time settings.                                         */
/*===========================================================================*/

/**
 * @brief   ADCD1 enable switch.
 */
#if !defined(ING916_ADC_USE_SADC) || defined(__DOXYGEN__)
#define ING916_ADC_USE_SADC                 FALSE
#endif

/*===========================================================================*/
/* Derived constants and error checks.                                       */
/*===========================================================================*/

#if ING916_ADC_USE_SADC == FALSE
#error "ADC driver activated but no ADC peripheral assigned"
#endif

/*===========================================================================*/
/* Driver data structures and types.                                         */
/*===========================================================================*/

/**
 * @brief   ADC sample data type.
 */
typedef uint16_t adcsample_t;

/**
 * @brief   Channels number in a conversion group.
 */
typedef uint16_t adc_channels_num_t;

/**
 * @brief   Type of an ADC error mask.
 */
typedef uint32_t adcerror_t;

/*===========================================================================*/
/* Driver macros.                                                            */
/*===========================================================================*/

/**
 * @brief   Low level fields of the ADC driver structure.
 */
#define adc_lld_driver_fields                                               \
  /* Row being filled.*/                                                    \
  size_t                    row;                                            \
  /* Rank of the last sample stored in the row, -1 for none.*/              \
  int                       last_rank;

/**
 * @brief   Low level fields of the ADC configuration structure.
 */
#define adc_lld_config_fields                                               \
  /* ADC clock divider of the 24 MHz oscillator, 0 for the default (4).*/   \
  uint8_t                   clkdiv;

/**
 * @brief   Low level fields of the ADC configuration structure.
 */
#define adc_lld_configuration_group_fields                                  \
  /* Channels, a bit each (bit 0: channel 0). Their number must be          \
     num_channels.*/                                                        \
  uint16_t                  channels;                                       \
  /* ADC clocks between two scans of the channels.*/                        \
  uint32_t                  loop_delay;

/*===========================================================================*/
/* External declarations.                                                    */
/*===========================================================================*/

#if (ING916_ADC_USE_SADC == TRUE) && !defined(__DOXYGEN__)
extern ADCDriver ADCD1;
#endif

#ifdef __cplusplus
extern "C" {
#endif
  void adc_lld_init(void);
  void adc_lld_start(ADCDriver *adcp);
  void adc_lld_stop(ADCDriver *adcp);
  void adc_lld_start_conversion(ADCDriver *adcp);
  void adc_lld_stop_conversion(ADCDriver *adcp);
  float adcING916ToVolts(adcsample_t sample);
  int ing916AdcFactoryReady(void);
#ifdef __cplusplus
}
#endif

#endif /* HAL_USE_ADC == TRUE */

#endif /* HAL_ADC_LLD_H */

/** @} */
