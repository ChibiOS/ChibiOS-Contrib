/*
    ChibiOS - Copyright (C) 2026 Xael South.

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
 * @file    IMX23/IMX23xx/imx23_lradc.c
 * @brief   i.MX23 LRADC driver (polled channel reads + 4-wire touch).
 *
 * @addtogroup IMX23
 * @{
 */

#include "hal.h"

#include "imx23_lradc.h"

/*===========================================================================*/
/* Module local definitions.                                                 */
/*===========================================================================*/

#define IMX23_REG32(addr)   (*(volatile uint32_t *)(addr))

static MUTEX_DECL(lradc_mutex);

/*===========================================================================*/
/* Module local functions.                                                   */
/*===========================================================================*/

/* Caller holds lradc_mutex. */
static msg_t lradc_convert(uint8_t pad, sysinterval_t timeout, uint32_t *value) {
  systime_t t0 = chVTGetSystemTimeX();

  IMX23_REG_CLR(IMX23_LRADC_CTRL0, 1U);
  IMX23_REG_CLR(IMX23_LRADC_CTRL2, 1U << 24);
  IMX23_REG_CLR(IMX23_LRADC_CTRL4, IMX23_LRADC_CTRL4_SELECT_MASK(0U));
  IMX23_REG_SET(IMX23_LRADC_CTRL4, IMX23_LRADC_CTRL4_SELECT(0U, pad));
  IMX23_REG32(IMX23_LRADC_CH(0U)) = 0U;
  IMX23_REG_CLR(IMX23_LRADC_CTRL1, IMX23_LRADC_CTRL1_LRADC_IRQ(0U));
  IMX23_REG_SET(IMX23_LRADC_CTRL0, 1U);

  while ((IMX23_REG32(IMX23_LRADC_CTRL1) &
          IMX23_LRADC_CTRL1_LRADC_IRQ(0U)) == 0U) {
    if ((timeout != TIME_INFINITE) &&
        (chVTTimeElapsedSinceX(t0) >= timeout)) {
      IMX23_REG_CLR(IMX23_LRADC_CTRL0, 1U);
      return MSG_TIMEOUT;
    }
    chThdSleepMilliseconds(1U);
  }

  *value = IMX23_REG32(IMX23_LRADC_CH(0U)) & IMX23_LRADC_CH_VALUE_MASK;
  IMX23_REG_CLR(IMX23_LRADC_CTRL1, IMX23_LRADC_CTRL1_LRADC_IRQ(0U));
  return MSG_OK;
}

/*===========================================================================*/
/* Module exported functions.                                                */
/*===========================================================================*/

void imx23_lradc_init(void) {

  chMtxLock(&lradc_mutex);
  IMX23_REG_CLR(IMX23_LRADC_CTRL0, IMX23_LRADC_CTRL0_SFTRST |
                                   IMX23_LRADC_CTRL0_CLKGATE);
  IMX23_REG_CLR(IMX23_LRADC_CTRL0, IMX23_LRADC_CTRL0_TOUCH_MASK);
  IMX23_REG_SET(IMX23_LRADC_CTRL0, IMX23_LRADC_CTRL0_TOUCH_DETECT_EN);
  chThdSleepMilliseconds(5U);
  chMtxUnlock(&lradc_mutex);
}

msg_t imx23_lradc_read(uint8_t pad, sysinterval_t timeout, uint32_t *value) {
  msg_t result;

  if ((pad > 7U) || (value == NULL)) {
    return MSG_RESET;
  }
  chMtxLock(&lradc_mutex);
  result = lradc_convert(pad, timeout, value);
  chMtxUnlock(&lradc_mutex);
  return result;
}

bool imx23_lradc_touch_detect(void) {
  bool pressed;

  chMtxLock(&lradc_mutex);
  pressed = (IMX23_REG32(IMX23_LRADC_STATUS) &
             IMX23_LRADC_STATUS_TOUCH_DETECT_RAW) != 0U;
  chMtxUnlock(&lradc_mutex);
  return pressed;
}

int imx23_lradc_touch_read(const imx23_lradc_ts_t *ts, uint16_t *x_raw,
                           uint16_t *y_raw) {
  uint32_t x, y;
  msg_t result;

  if ((ts == NULL) || (x_raw == NULL) || (y_raw == NULL) ||
      (ts->x_sense > 7U) || (ts->y_sense > 7U)) {
    return MSG_RESET;
  }
  chMtxLock(&lradc_mutex);
  if ((IMX23_REG32(IMX23_LRADC_STATUS) &
       IMX23_LRADC_STATUS_TOUCH_DETECT_RAW) == 0U) {
    chMtxUnlock(&lradc_mutex);
    return IMX23_LRADC_TOUCH_RELEASED;
  }

  IMX23_REG_CLR(IMX23_LRADC_CTRL0, IMX23_LRADC_CTRL0_TOUCH_MASK);
  IMX23_REG_SET(IMX23_LRADC_CTRL0, IMX23_LRADC_CTRL0_XP |
                                   IMX23_LRADC_CTRL0_XM);
  chThdSleepMilliseconds(5U);
  result = lradc_convert(ts->y_sense, TIME_MS2I(10), &x);

  if (result == MSG_OK) {
    IMX23_REG_CLR(IMX23_LRADC_CTRL0, IMX23_LRADC_CTRL0_TOUCH_MASK);
    IMX23_REG_SET(IMX23_LRADC_CTRL0, IMX23_LRADC_CTRL0_YP |
                                     IMX23_LRADC_CTRL0_YM);
    chThdSleepMilliseconds(5U);
    result = lradc_convert(ts->x_sense, TIME_MS2I(10), &y);
  }

  IMX23_REG_CLR(IMX23_LRADC_CTRL0, IMX23_LRADC_CTRL0_TOUCH_MASK);
  IMX23_REG_SET(IMX23_LRADC_CTRL0, IMX23_LRADC_CTRL0_TOUCH_DETECT_EN);
  chThdSleepMilliseconds(5U);
  if (result == MSG_OK) {
    if ((IMX23_REG32(IMX23_LRADC_STATUS) &
         IMX23_LRADC_STATUS_TOUCH_DETECT_RAW) == 0U) {
      result = IMX23_LRADC_TOUCH_RELEASED;
    }
    else {
      *x_raw = (uint16_t)x;
      *y_raw = (uint16_t)y;
    }
  }
  chMtxUnlock(&lradc_mutex);
  return result;
}

/** @} */
