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
 * @file    ING916/hal_adc_lld.c
 * @brief   ING916 ADC subsystem low level driver source.
 * @details On the SDK's ADC driver (peripheral_adc.c, through
 *          ing916_sdk_adc.c), set up as the chip's vendor firmware does:
 *          ADC clock = 24 MHz / 4, calibration, then the 1.2 V reference
 *          measured to calibrate the voltage conversion. Conversions run in
 *          the ADC's continuous mode, the interrupt firing when the FIFO
 *          holds a row of samples; each FIFO entry carries its channel.
 *
 * @addtogroup ADC
 * @{
 */

#include "hal.h"
#include "peripheral_sysctrl.h"
#include "peripheral_adc.h"

#if (HAL_USE_ADC == TRUE) || defined(__DOXYGEN__)

/*===========================================================================*/
/* Driver local definitions.                                                 */
/*===========================================================================*/

#define DEFAULT_CLKDIV              4U
/* The interrupt trigger level is four bits wide.*/
#define MAX_TRIGGER                 15U

/*===========================================================================*/
/* Driver exported variables.                                                */
/*===========================================================================*/

/** @brief ADC1 driver identifier.*/
#if (ING916_ADC_USE_SADC == TRUE) || defined(__DOXYGEN__)
ADCDriver ADCD1;
#endif

/*===========================================================================*/
/* Driver local variables and types.                                         */
/*===========================================================================*/

/* The SDK keeps a pointer to it.*/
static SADC_ftCali_t adc_cali;

/*===========================================================================*/
/* Driver local functions.                                                   */
/*===========================================================================*/

static unsigned rank_of(uint16_t channels, unsigned ch) {

  return (unsigned)__builtin_popcount(channels & ((1U << ch) - 1U));
}

/* A row is complete (or cut short by a new one). Returns false when the
   conversion ended.*/
static bool row_done(ADCDriver *adcp) {
  size_t rows = adcp->row + 1U;

  adcp->last_rank = -1;
  if (adcp->grpp->circular && (adcp->depth > 1U) &&
      (rows == adcp->depth / 2U)) {
    _adc_isr_half_code(adcp);
  }
  if (rows < adcp->depth) {
    adcp->row = rows;
    return true;
  }
  adcp->row = 0U;
  _adc_isr_full_code(adcp);
  return (adcp->grpp != NULL) && (adcp->state == ADC_ACTIVE);
}

static void serve_interrupt(ADCDriver *adcp) {
  const ADCConversionGroup *grpp = adcp->grpp;

  if ((grpp == NULL) || (adcp->state != ADC_ACTIVE)) {
    ADC_ClrFifo();
    return;
  }
  while (!ADC_GetFifoEmpty()) {
    uint32_t data = ADC_PopFifoData();
    unsigned ch = (unsigned)ADC_GetDataChannel(data);
    int rank;

    if ((ch >= ING916_ADC_CHANNELS) ||
        ((grpp->channels & (1U << ch)) == 0U)) {
      continue;
    }
    rank = (int)rank_of(grpp->channels, ch);
    if ((adcp->last_rank >= 0) && (rank <= adcp->last_rank)) {
      /* A sample went missing: the row starts over in the next one.*/
      if (!row_done(adcp)) {
        break;
      }
    }
    adcp->samples[adcp->row * grpp->num_channels + (size_t)rank] =
        ADC_GetData(data);
    adcp->last_rank = rank;
    if ((size_t)rank + 1U == grpp->num_channels) {
      if (!row_done(adcp)) {
        break;
      }
    }
  }
}

/*===========================================================================*/
/* Driver interrupt handlers.                                                */
/*===========================================================================*/

static ING916_IRQ_HANDLER(adc_isr) {
  OSAL_IRQ_PROLOGUE();
  serve_interrupt((ADCDriver *)user_data);
  OSAL_IRQ_EPILOGUE();
  return 0U;
}

/*===========================================================================*/
/* Driver exported functions.                                                */
/*===========================================================================*/

/**
 * @brief   Low level ADC driver initialization.
 *
 * @notapi
 */
void adc_lld_init(void) {

  adcObjectInit(&ADCD1);
}

/**
 * @brief   Configures and activates the ADC peripheral.
 * @note    Calibrating takes the ADC a little while; the calls wait for it.
 *
 * @param[in] adcp      pointer to the @p ADCDriver object
 *
 * @notapi
 */
void adc_lld_start(ADCDriver *adcp) {
  uint8_t div = DEFAULT_CLKDIV;

  if ((adcp->config != NULL) && (adcp->config->clkdiv != 0U)) {
    div = adcp->config->clkdiv;
  }
  if (adcp->state == ADC_STOP) {
    SYSCTRL_ClearClkGate(SYSCTRL_ITEM_APB_ADC);
    SYSCTRL_SetAdcClkDiv(div);
    SYSCTRL_ReleaseBlock(SYSCTRL_ITEM_APB_ADC);
    ADC_Reset();
    ADC_ftInitCali(&adc_cali);
    ADC_Calibration(SINGLE_END_MODE);
    ADC_VrefCalibration();
    ADC_DisableAllChannels();
    ADC_IntEnable(0);
    ADC_ClrFifo();
    ing916IrqRegister(PLATFORM_CB_IRQ_SADC, adc_isr, adcp);
  }
}

/**
 * @brief   Deactivates the ADC peripheral.
 *
 * @param[in] adcp      pointer to the @p ADCDriver object
 *
 * @notapi
 */
void adc_lld_stop(ADCDriver *adcp) {

  if (adcp->state == ADC_READY) {
    ing916IrqUnregister(PLATFORM_CB_IRQ_SADC);
    ADC_Start(0);
    /* Not ADC_AdcClose(): it frees the calibration, which is static.*/
    ADC_Reset();
    SYSCTRL_SetClkGate(SYSCTRL_ITEM_APB_ADC);
  }
}

/**
 * @brief   Starts an ADC conversion.
 *
 * @param[in] adcp      pointer to the @p ADCDriver object
 *
 * @notapi
 */
void adc_lld_start_conversion(ADCDriver *adcp) {
  const ADCConversionGroup *grpp = adcp->grpp;
  unsigned ch;

  osalDbgCheck((grpp->channels != 0U) &&
               (grpp->channels < (1U << ING916_ADC_CHANNELS)) &&
               ((unsigned)__builtin_popcount(grpp->channels) ==
                grpp->num_channels));

  adcp->row = 0U;
  adcp->last_rank = -1;

  ADC_Start(0);
  ADC_DisableAllChannels();
  ADC_ClrFifo();
  ADC_SetAdcMode(CONVERSION_MODE);
  ADC_SetAdcCtrlMode(CONTINUES_MODE);
  ADC_PgaParaSet(PGA_PARA_0);
  ADC_PgaEnable(0);
  ADC_SetInputMode(SINGLE_END_MODE);
  for (ch = 0U; ch < ING916_ADC_CHANNELS; ch++) {
    if ((grpp->channels & (1U << ch)) != 0U) {
      ADC_EnableChannel((SADC_channelId)ch, 1);
    }
  }
  ADC_SetIntTrig((uint8_t)((grpp->num_channels > MAX_TRIGGER) ?
                           MAX_TRIGGER : grpp->num_channels));
  ADC_IntEnable(1);
  ADC_SetLoopDelay(grpp->loop_delay);
  ADC_EnableCtrlSignal();
  ADC_Start(1);
}

/**
 * @brief   Stops an ongoing conversion.
 *
 * @param[in] adcp      pointer to the @p ADCDriver object
 *
 * @notapi
 */
void adc_lld_stop_conversion(ADCDriver *adcp) {

  (void)adcp;
  ADC_Start(0);
  ADC_IntEnable(0);
  ADC_DisableAllChannels();
  ADC_ClrFifo();
}

/**
 * @brief   Converts a sample to volts at the pin.
 * @return  The voltage, or 0 when the ADC is uncalibrated (no factory data).
 *
 * @api
 */
float adcING916ToVolts(adcsample_t sample) {

  return ADC_GetVol(sample);
}

#endif /* HAL_USE_ADC == TRUE */

/** @} */
