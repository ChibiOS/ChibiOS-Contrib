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
 * @file    ING916/ing916_sdk_adc.c
 * @brief   Compiles the INGCHIPS SDK's peripheral_adc.c, with read-only
 *          factory data getters.
 * @details The SDK's ADC calibration reads the chip's factory data through
 *          eflash.c, whose getters rewrite the factory data sector at
 *          0x02001000 when they find no valid copy there. Nothing in the
 *          port may write that sector, so the ADC code gets read-only
 *          getters instead: without a valid copy (the chip's vendor
 *          firmware normally makes one) the ADC runs uncalibrated, and
 *          ing916AdcFactoryReady() says so.
 */

#include <stdint.h>
#include "eflash.h"

static int adc_factory_data_ready(void);
static const factory_calib_data_t *adc_factory_calib_data(void);
static const void *adc_calib_data(void);

#define flash_prepare_factory_data          adc_factory_data_ready
#define flash_get_factory_calib_data        adc_factory_calib_data
#define flash_get_adc_calib_data            adc_calib_data

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wsign-compare"
#pragma GCC diagnostic ignored "-Wunused-variable"
#pragma GCC diagnostic ignored "-Wunused-parameter"
#pragma GCC diagnostic ignored "-Wparentheses"
#pragma GCC diagnostic ignored "-Wstrict-prototypes"
#pragma GCC diagnostic ignored "-Wold-style-declaration"

#include "peripheral_adc.c"

#pragma GCC diagnostic pop

#undef flash_prepare_factory_data
#undef flash_get_factory_calib_data
#undef flash_get_adc_calib_data

/* The copy of the factory data, as eflash.c lays it out and checks it.*/
#define FACTORY_DATA_LOC                    (0x02000000U + 0x1000U)
#define FACTORY_MAGIC_0                     0x494e4743U
#define FACTORY_MAGIC_1                     0x48495053U
#define FACTORY_EXTRA_DATA_LEN              320U

#pragma pack(push, 1)
typedef struct {
  die_info_t            die_info;
  factory_calib_data_t  calib;
} factory_data_t;
#pragma pack(pop)

/* As eflash.c computes it (its "& ~4" included).*/
#define FACTORY_CHECK_LEN                                                   \
  (((sizeof(factory_data_t) + FACTORY_EXTRA_DATA_LEN) + 3U) & ~4U)

static int adc_factory_data_ready(void) {
  const die_info_t *p = (const die_info_t *)FACTORY_DATA_LOC;
  const uint32_t *w = (const uint32_t *)FACTORY_DATA_LOC;
  uint32_t sum = 0U;
  uint32_t i;

  if ((p->cid[0] != FACTORY_MAGIC_0) || (p->cid[1] != FACTORY_MAGIC_1)) {
    return 1;
  }
  for (i = 0U; i < (FACTORY_CHECK_LEN >> 2); i++) {
    sum += w[i];
  }
  return (sum == *(const uint32_t *)(FACTORY_DATA_LOC + FACTORY_CHECK_LEN)) ?
         0 : 1;
}

static const factory_calib_data_t *adc_factory_calib_data(void) {

  return (adc_factory_data_ready() == 0) ?
         &((const factory_data_t *)FACTORY_DATA_LOC)->calib : NULL;
}

static const void *adc_calib_data(void) {

  return (adc_factory_data_ready() == 0) ?
         (const void *)(FACTORY_DATA_LOC + sizeof(factory_data_t)) : NULL;
}

/**
 * @brief   Whether the chip's factory calibration data is there.
 * @return  true if the SDK's ADC calibration can use it.
 */
int ing916AdcFactoryReady(void) {

  return adc_factory_data_ready() == 0;
}
