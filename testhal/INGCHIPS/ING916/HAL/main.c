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

/*
 * Hardware tests for the port's HAL drivers, over a USB serial port
 * (CDC-ACM, pid.codes test ID 1209:0001). One command per line:
 *
 *   info       clocks, uptime, ADC factory calibration
 *   gpt        GPTD1-3 on each clock source: continuous, one-shot, polled
 *   wdg        watchdog fed for 3 s (no reset expected), then stopped
 *   wdg bite   watchdog not fed: the chip resets within about 0.5 s
 *   adc        channels 4 and 9 (1.2 V reference), linear and circular
 *   ds light N the platform's power saving for N s, plain sleep only
 *              (ds lightr N: with the platform's automatic clock reduction;
 *              ds off N: without power saving, for reference)
 *   ds deep N  the same with deep sleep: USB is stopped for N s (key S
 *              wakes the chip early), "dsr" prints the results after
 *   dsf        the ds checkpoints saved in flash (sector 0x02069000)
 *   boot       jump to the vendor bootloader
 *
 * 60 s without a command, 20 s without a USB host, or a command still
 * running after 30 s (a driver stuck) jump to the bootloader: commands run
 * in a thread below the one watching the time. Results are text lines;
 * "FAIL" marks a check that failed.
 */

#include <string.h>

#include "ch.h"
#include "hal.h"
#include "chprintf.h"
#include "platform_api.h"
#include "peripheral_sysctrl.h"
#include "peripheral_pinctrl.h"
#include "peripheral_gpio.h"
#include "ing916_rescue.h"
#include "ing916_power.h"
#include "ing916_gen_os.h"
#include "usbcfg.h"

#define START_FAIL_DELAY_MS         1500U
#define CONFIGURE_TIMEOUT_MS        20000U
#define IDLE_TIMEOUT_MS             60000U
#define COMMAND_TIMEOUT_MS          90000U

static BaseSequentialStream *out = (BaseSequentialStream *)&SDU1;

/* Runs on the platform's stack, before the platform starts the OS.*/
void ing916_app_init(void) {
  ing916RescueInit();
}

static uint32_t us_now(void) {
  return (uint32_t)platform_get_us_time();
}

static void leave(void) {
  usbDisconnectBus(&USBD1);
  USBD1.otg->GAHBCFG &= ~GAHBCFG_GINTMSK;
  SYSCTRL_USBPhyConfig(0, 0);
  chThdSleepMilliseconds(500);
  usbConnectBus(&USBD1);
  ing916JumpToBootloader();
}

/*===========================================================================*/
/* info                                                                      */
/*===========================================================================*/

static void cmd_info(void) {
  chprintf(out, "hclk %lu pclk %lu slow %lu Hz\r\n",
           (unsigned long)SYSCTRL_GetHClk(), (unsigned long)SYSCTRL_GetPClk(),
           (unsigned long)SYSCTRL_GetSlowClk());
  chprintf(out, "uptime %lu ms\r\n",
           (unsigned long)TIME_I2MS(chVTGetSystemTime()));
  chprintf(out, "adc factory calibration %s\r\n",
           ing916AdcFactoryReady() ? "yes" : "no");
}

/*===========================================================================*/
/* gpt                                                                       */
/*===========================================================================*/

static volatile uint32_t gpt_count;

static void gpt_cb(GPTDriver *gptp) {
  (void)gptp;
  gpt_count++;
}

/* Measured rate of the 32 kHz clock, which is approximate: timings on
   it are checked against this.*/
static uint32_t rt_hz;

static void measure_rt(GPTDriver *gptp) {
  static const GPTConfig cfg = {.frequency = ING916_GPT_FREQ_32K,
                                .callback = gpt_cb};
  uint32_t t0, us;

  gptStart(gptp, &cfg);
  t0 = us_now();
  gptPolledDelay(gptp, 3277U);
  us = us_now() - t0;
  gptStop(gptp);
  rt_hz = (uint32_t)((3277ULL * 1000000U + us / 2U) / us);
}

static bool gpt_test(GPTDriver *gptp, const char *name, uint32_t freq,
                     const char *src) {
  GPTConfig cfg = {.frequency = freq, .callback = gpt_cb};
  uint32_t interval = freq / 1000U;
  uint32_t hz = freq == ING916_GPT_FREQ_32K ? rt_hz : freq;
  uint32_t t0, us, expected, n, c0, c1, lo, hi;
  bool ok = true;

  gptStart(gptp, &cfg);

  /* Continuous, 1 ms period, for about 200 ms.*/
  gpt_count = 0U;
  t0 = us_now();
  gptStartContinuous(gptp, interval);
  chThdSleepMilliseconds(5);
  c0 = gptGetCounterX(gptp);
  chThdSleepMilliseconds(195);
  c1 = gptGetCounterX(gptp);
  gptStopTimer(gptp);
  us = us_now() - t0;
  n = gpt_count;
  expected = (uint32_t)(((uint64_t)us * hz) / ((uint64_t)interval * 1000000U));
  if ((n + 2U < expected) || (n > expected + 2U)) {
    ok = false;
  }
  chprintf(out, "%s %s %lu Hz (real %lu): continuous %lu ticks in %lu us (expected %lu)%s, counter %lu %lu\r\n",
           name, src, (unsigned long)freq, (unsigned long)hz,
           (unsigned long)n, (unsigned long)us,
           (unsigned long)expected, ok ? "" : " FAIL",
           (unsigned long)c0, (unsigned long)c1);

  /* One-shot, 5 ms.*/
  gpt_count = 0U;
  gptStartOneShot(gptp, interval * 5U);
  chThdSleepMilliseconds(20);
  n = gpt_count;
  if ((n != 1U) || (gptp->state != GPT_READY)) {
    ok = false;
  }
  chprintf(out, "%s %s: one-shot %lu tick(s), state %s%s\r\n", name, src,
           (unsigned long)n, gptp->state == GPT_READY ? "ready" : "not ready",
           ((n == 1U) && (gptp->state == GPT_READY)) ? "" : " FAIL");

  /* Polled, 5 ms.*/
  lo = (uint32_t)((interval * 5ULL * 1000000U) / hz) - 100U;
  hi = lo + 400U;
  t0 = us_now();
  gptPolledDelay(gptp, interval * 5U);
  us = us_now() - t0;
  if ((us < lo) || (us > hi)) {
    ok = false;
  }
  chprintf(out, "%s %s: polled %lu ticks took %lu us%s\r\n", name, src,
           (unsigned long)(interval * 5U), (unsigned long)us,
           ((us >= lo) && (us <= hi)) ? "" : " FAIL");

  gptStop(gptp);
  return ok;
}

/* The polled delay's steps by hand, bounded, with the registers.*/
static void cmd_gpt(void) {
  static const struct {
    GPTDriver   *gptp;
    const char  *name;
  } timers[] = {{&GPTD1, "GPTD1"}, {&GPTD2, "GPTD2"}, {&GPTD3, "GPTD3"}};
  bool ok = true;
  unsigned i;

  measure_rt(&GPTD1);
  chprintf(out, "32 kHz clock measured at %lu Hz%s\r\n", (unsigned long)rt_hz,
           ((rt_hz > 31000U) && (rt_hz < 34000U)) ? "" : " FAIL");
  ok &= (rt_hz > 31000U) && (rt_hz < 34000U);
  for (i = 0U; i < 3U; i++) {
    ok &= gpt_test(timers[i].gptp, timers[i].name, SYSCTRL_GetPClk(), "pclk");
    ok &= gpt_test(timers[i].gptp, timers[i].name, 2000000U, "osc/12");
    ok &= gpt_test(timers[i].gptp, timers[i].name, ING916_GPT_FREQ_32K, "32k");
  }
  chprintf(out, "gpt %s\r\n", ok ? "ok" : "FAIL");
}

/*===========================================================================*/
/* wdg                                                                       */
/*===========================================================================*/

static void cmd_wdg(bool bite) {
  static const WDGConfig fed = {
    .stage1 = ING916_WDG_STAGE1_1S, .stage2 = ING916_WDG_STAGE2_500MS
  };
  static const WDGConfig starved = {
    .stage1 = ING916_WDG_STAGE1_250MS, .stage2 = ING916_WDG_STAGE2_250MS
  };
  unsigned i;

  if (bite) {
    chprintf(out, "wdg: not fed, expect a reset in about 0.5 s\r\n");
    chThdSleepMilliseconds(50);
    wdgStart(&WDGD1, &starved);
    for (i = 0U; i < 30U; i++) {
      chThdSleepMilliseconds(100);
      chprintf(out, "%u ms: ctrl %08lx st %08lx\r\n", (i + 1U) * 100U,
               (unsigned long)APB_WDT->Ctrl, (unsigned long)APB_WDT->St);
    }
    wdgStop(&WDGD1);
    chprintf(out, "wdg bite: no reset after 3 s FAIL\r\n");
    return;
  }
  wdgStart(&WDGD1, &fed);
  for (i = 0U; i < 10U; i++) {
    chThdSleepMilliseconds(300);
    wdgReset(&WDGD1);
  }
  wdgStop(&WDGD1);
  chprintf(out, "wdg: fed every 300 ms for 3 s (timeout 1.5 s), no reset\r\n");
  chThdSleepMilliseconds(2000);
  chprintf(out, "wdg: stopped, no reset 2 s later\r\nwdg ok\r\n");
}

/*===========================================================================*/
/* adc                                                                       */
/*===========================================================================*/

#define ADC_DEPTH                   8U
#define ADC_CIRC_DEPTH              16U

static adcsample_t samples[2U * ADC_DEPTH];
static adcsample_t circ[ADC_CIRC_DEPTH];
static volatile uint32_t adc_halves, adc_fulls;

static void adc_circ_cb(ADCDriver *adcp) {
  if (adcIsBufferComplete(adcp)) {
    adc_fulls++;
  }
  else {
    adc_halves++;
  }
}

static void cmd_adc(void) {
  static const ADCConfig cfg = {.clkdiv = 0U};
  static const ADCConversionGroup lin = {
    .circular = false, .num_channels = 2U, .end_cb = NULL, .error_cb = NULL,
    .channels = (1U << 4) | (1U << ING916_ADC_CH_VREF), .loop_delay = 0x49BU
  };
  static const ADCConversionGroup cg = {
    .circular = true, .num_channels = 1U, .end_cb = adc_circ_cb,
    .error_cb = NULL, .channels = 1U << ING916_ADC_CH_VREF,
    .loop_delay = 0x49BU
  };
  static const uint8_t chs[2] = {4U, ING916_ADC_CH_VREF};
  uint32_t t0, us;
  msg_t msg;
  bool ok = true;
  unsigned c, i;

  t0 = us_now();
  adcStart(&ADCD1, &cfg);
  us = us_now() - t0;
  chprintf(out, "adc: start (calibration) took %lu us, factory data %s\r\n",
           (unsigned long)us, ing916AdcFactoryReady() ? "yes" : "no");

  memset(samples, 0xFF, sizeof(samples));
  t0 = us_now();
  msg = adcConvert(&ADCD1, &lin, samples, ADC_DEPTH);
  us = us_now() - t0;
  chprintf(out, "adc: linear %u x %u samples in %lu us, %s\r\n",
           (unsigned)ADC_DEPTH, 2U, (unsigned long)us,
           msg == MSG_OK ? "ok" : "FAIL");
  if (msg != MSG_OK) {
    ok = false;
  }
  for (c = 0U; c < 2U; c++) {
    uint32_t sum = 0U, lo = 0xFFFFU, hi = 0U;
    for (i = 0U; i < ADC_DEPTH; i++) {
      uint32_t s = samples[i * 2U + c];
      sum += s;
      lo = s < lo ? s : lo;
      hi = s > hi ? s : hi;
    }
    if (hi > ING916_ADC_MAX) {
      ok = false;
    }
    chprintf(out, "adc: ch%u avg %lu min %lu max %lu = %lu mV%s\r\n",
             (unsigned)chs[c], (unsigned long)(sum / ADC_DEPTH),
             (unsigned long)lo, (unsigned long)hi,
             (unsigned long)(adcING916ToVolts((adcsample_t)(sum / ADC_DEPTH)) *
                             1000.0f),
             hi > ING916_ADC_MAX ? " FAIL (unfilled)" : "");
  }

  adc_halves = 0U;
  adc_fulls = 0U;
  adcStartConversion(&ADCD1, &cg, circ, ADC_CIRC_DEPTH);
  chThdSleepMilliseconds(100);
  adcStopConversion(&ADCD1);
  if ((adc_fulls == 0U) || (adc_halves + 1U < adc_fulls) ||
      (adc_halves > adc_fulls + 1U)) {
    ok = false;
  }
  chprintf(out, "adc: circular 100 ms: %lu halves, %lu fulls, last %u\r\n",
           (unsigned long)adc_halves, (unsigned long)adc_fulls,
           (unsigned)circ[ADC_CIRC_DEPTH - 1U]);

  adcStop(&ADCD1);
  chprintf(out, "adc %s\r\n", ok ? "ok" : "FAIL");
}

/*===========================================================================*/
/* Pads                                                                      */
/*===========================================================================*/

/* Pads the GMK68 leaves unconnected to anything QMK uses (matrix, LEDs,
   USB, VBUS, charge, battery): the loopback tests use them.*/
static const uint8_t free_pads[] = {1, 5, 6, 19, 20, 24, 25, 26, 29, 38, 40, 41};

static const struct {
  io_source_t   src;
  const char    *name;
} out_funcs[] = {
  {IO_SOURCE_UART0_TXD, "U0TX"}, {IO_SOURCE_UART1_TXD, "U1TX"},
  {IO_SOURCE_SPI0_CLK_OUT, "S0CK"}, {IO_SOURCE_SPI0_MOSI_OUT, "S0DO"},
  {IO_SOURCE_SPI1_CLK_OUT, "S1CK"}, {IO_SOURCE_SPI1_MOSI_OUT, "S1DO"},
  {IO_SOURCE_I2C0_SCL_OUT, "I0CL"}, {IO_SOURCE_I2C0_SDA_OUT, "I0DA"},
  {IO_SOURCE_PWM0_A, "P0A"}, {IO_SOURCE_PWM0_B, "P0B"},
  {IO_SOURCE_PWM1_A, "P1A"}, {IO_SOURCE_PWM1_B, "P1B"},
  {IO_SOURCE_PWM2_A, "P2A"}, {IO_SOURCE_PWM2_B, "P2B"},
  {IO_SOURCE_I2C1_SCL_OUT, "I1CL"}, {IO_SOURCE_I2C1_SDA_OUT, "I1DA"},
};

/* Lists which output functions each free pad can carry.*/
static void list_pads(const uint8_t *pads, size_t np) {
  unsigned i, f;

  for (i = 0U; i < np; i++) {
    chprintf(out, "pad %2u:", (unsigned)pads[i]);
    for (f = 0U; f < sizeof(out_funcs) / sizeof(out_funcs[0]); f++) {
      if (PINCTRL_SetPadMux(pads[i], out_funcs[f].src) == 0) {
        chprintf(out, " %s", out_funcs[f].name);
      }
    }
    (void)PINCTRL_SetPadMux(pads[i], IO_SOURCE_GPIO);
    chprintf(out, " | in:");
    if (PINCTRL_SelUartIn(UART_PORT_0, pads[i], IO_NOT_A_PIN) == 0) {
      chprintf(out, " U0RX");
    }
    (void)PINCTRL_SelUartIn(UART_PORT_0, IO_NOT_A_PIN, IO_NOT_A_PIN);
    if (PINCTRL_SelUartIn(UART_PORT_1, pads[i], IO_NOT_A_PIN) == 0) {
      chprintf(out, " U1RX");
    }
    (void)PINCTRL_SelUartIn(UART_PORT_1, IO_NOT_A_PIN, IO_NOT_A_PIN);
    if (PINCTRL_SelSpiPins(SPI_PORT_0, IO_NOT_A_PIN, IO_NOT_A_PIN, IO_NOT_A_PIN,
                           IO_NOT_A_PIN, pads[i], IO_NOT_A_PIN) != -5) {
      chprintf(out, " S0DI");
    }
    if (PINCTRL_SelSpiPins(SPI_PORT_1, IO_NOT_A_PIN, IO_NOT_A_PIN, IO_NOT_A_PIN,
                           IO_NOT_A_PIN, pads[i], IO_NOT_A_PIN) != -5) {
      chprintf(out, " S1DI");
    }
    (void)PINCTRL_SelSpiPins(SPI_PORT_0, IO_NOT_A_PIN, IO_NOT_A_PIN, IO_NOT_A_PIN,
                             IO_NOT_A_PIN, IO_NOT_A_PIN, IO_NOT_A_PIN);
    (void)PINCTRL_SelSpiPins(SPI_PORT_1, IO_NOT_A_PIN, IO_NOT_A_PIN, IO_NOT_A_PIN,
                             IO_NOT_A_PIN, IO_NOT_A_PIN, IO_NOT_A_PIN);
    (void)PINCTRL_SetPadMux(pads[i], IO_SOURCE_GPIO);
    chprintf(out, "\r\n");
    chThdSleepMilliseconds(20);
  }
}

/* The GMK68's matrix pads: rows (driven) then columns (pulled down).*/
static const uint8_t row_pads[] = {39, 7, 8, 9, 10};
static const uint8_t col_pads[] = {37, 36, 21, 22, 0, 14, 13, 12, 31, 35, 34,
                                   33, 32, 15, 4, 3, 2};

static void cmd_pads(void) {

  chprintf(out, "free pads:\r\n");
  list_pads(free_pads, sizeof(free_pads));
  chprintf(out, "matrix rows:\r\n");
  list_pads(row_pads, sizeof(row_pads));
  chprintf(out, "matrix columns:\r\n");
  list_pads(col_pads, sizeof(col_pads));
  chprintf(out, "pads ok\r\n");
}

static void pad_dir(uint8_t pad, bool oe, bool ie) {
  GIO_TypeDef *g = pad >= 21U ? APB_GPIO1 : APB_GPIO0;
  uint32_t bit = 1U << (pad >= 21U ? pad - 21U : pad);

  g->ChDir = oe ? (g->ChDir | bit) : (g->ChDir & ~bit);
  g->IOIE = ie ? (g->IOIE | bit) : (g->IOIE & ~bit);
}

static uint8_t pad_in(uint8_t pad) {
  GIO_TypeDef *g = pad >= 21U ? APB_GPIO1 : APB_GPIO0;

  return (uint8_t)((g->DataIn >> (pad >= 21U ? pad - 21U : pad)) & 1U);
}

static void pad_out(uint8_t pad, uint8_t v) {
  GIO_WriteValue((GIO_Index_t)pad, v);
}

/*
 * Two-pad links through held keys. A pad's input reads 0 while its output
 * driver is on, so a pad cannot read back its own output: the tests need a
 * second pad wired to the first. The matrix gives two: S joins row pad 8 to
 * column pad 21 and E joins row pad 7 to column pad 22, through the key's
 * diode. The row drives the high level, the column's pull-down gives the low
 * one, so the link's fall time bounds its speed.
 */
typedef struct {
  const char    *key;
  uint8_t       out, in;
} keylink_t;

static const keylink_t links[2] = {{"S", 8U, 21U}, {"E", 7U, 22U}};
static bool linked;
static uint32_t link_max_hz;

static void links_idle(void) {
  unsigned i;

  for (i = 0U; i < 2U; i++) {
    (void)PINCTRL_SetPadMux(links[i].out, IO_SOURCE_GPIO);
    (void)PINCTRL_SetPadMux(links[i].in, IO_SOURCE_GPIO);
    (void)PINCTRL_Pull(links[i].in, PINCTRL_PULL_DOWN);
    pad_dir(links[i].in, false, true);
    pad_out(links[i].out, 0U);
    pad_dir(links[i].out, true, false);
  }
}

/* Each row drives only its own column: both keys held, nothing else.*/
static bool links_held(void) {
  unsigned i, j;

  for (i = 0U; i < 2U; i++) {
    for (j = 0U; j < 2U; j++) {
      pad_out(links[j].out, j == i ? 1U : 0U);
    }
    chThdSleepMicroseconds(300);
    for (j = 0U; j < 2U; j++) {
      if (pad_in(links[j].in) != (j == i ? 1U : 0U)) {
        pad_out(links[i].out, 0U);
        return false;
      }
    }
  }
  pad_out(links[1].out, 0U);
  chThdSleepMicroseconds(300);
  return (pad_in(links[0].in) == 0U) && (pad_in(links[1].in) == 0U);
}

/* Time for the column to fall once its row stops driving, in ns.*/
static uint32_t link_fall_ns(const keylink_t *l) {
  uint32_t t0, us, n, reads = 0U;

  /* The cost of one read.*/
  chSysLock();
  t0 = us_now();
  for (n = 0U; n < 10000U; n++) {
    reads += pad_in(l->in);
  }
  us = us_now() - t0;
  chSysUnlock();
  (void)reads;
  pad_out(l->out, 1U);
  chThdSleepMicroseconds(100);
  chSysLock();
  pad_out(l->out, 0U);
  for (n = 0U; (n < 100000U) && (pad_in(l->in) != 0U); n++) {
  }
  chSysUnlock();
  return (uint32_t)(((uint64_t)n * us * 1000U) / 10000U);
}

/* Waits up to 60 s for S and E, then measures both links.*/
static bool cmd_keys_wait(void) {
  systime_t start = chVTGetSystemTime();
  unsigned stable = 0U, i;
  uint32_t worst = 0U;

  links_idle();
  chprintf(out, "hold S and E together (60 s)\r\n");
  while (stable < 10U) {
    if (chVTTimeElapsedSinceX(start) > TIME_S2I(60)) {
      chprintf(out, "S and E not held FAIL\r\n");
      return false;
    }
    stable = links_held() ? stable + 1U : 0U;
    chThdSleepMilliseconds(20);
  }
  for (i = 0U; i < 2U; i++) {
    uint32_t ns = link_fall_ns(&links[i]);
    chprintf(out, "key %s: pad %u to pad %u, falls in %lu ns\r\n", links[i].key,
             (unsigned)links[i].out, (unsigned)links[i].in, (unsigned long)ns);
    worst = ns > worst ? ns : worst;
  }
  /* A bit time of at least four fall times.*/
  /* The fall is only measured to a pad read; 1 Mbit/s fails over a key
     while the internal loopback passes, so at most 500 kbit/s.*/
  link_max_hz = worst < 500U ? 500000U : 250000000U / worst;
  chprintf(out, "links good to about %lu bit/s\r\n", (unsigned long)link_max_hz);
  return true;
}

/* Checked again after a test: a key let go spoils it.*/
static bool links_still_held(void) {
  bool ok;

  links_idle();
  ok = links_held();
  if (!ok) {
    chprintf(out, "a key was let go: results above unreliable FAIL\r\n");
  }
  return ok;
}

/* First free pad that can carry an output function.*/
static uint8_t pad_for(io_source_t src, uint8_t skip) {
  unsigned i;

  for (i = 0U; i < sizeof(free_pads); i++) {
    if ((free_pads[i] != skip) &&
        (PINCTRL_SetPadMux(free_pads[i], src) == 0)) {
      (void)PINCTRL_SetPadMux(free_pads[i], IO_SOURCE_GPIO);
      return free_pads[i];
    }
  }
  return ING916_NO_PAD;
}

/* Samples a pad for about ms milliseconds: high fraction (per mille) and
   rising edges per second.*/
static void sample_pad(uint8_t pad, uint32_t ms, uint32_t *duty_pm,
                       uint32_t *hz) {
  uint32_t t0 = us_now(), us, n = 0U, high = 0U, edges = 0U, first = 0U,
           last = 0U;
  uint8_t prev;

  prev = pad_in(pad);
  do {
    uint8_t v = pad_in(pad);
    n++;
    high += v;
    if ((v != 0U) && (prev == 0U)) {
      us = us_now();
      if (edges == 0U) {
        first = us;
      }
      last = us;
      edges++;
    }
    prev = v;
  } while ((us_now() - t0) < ms * 1000U);
  *duty_pm = (uint32_t)(((uint64_t)high * 1000U) / n);
  *hz = edges > 1U ? (uint32_t)(((uint64_t)(edges - 1U) * 1000000U) /
                                (last - first)) : 0U;
}

/*===========================================================================*/
/* uart                                                                      */
/*===========================================================================*/

static uint8_t utx[256], urx[256];

static void drain(SerialDriver *sdp) {
  uint8_t b;

  while (chnReadTimeout(sdp, &b, 1U, TIME_MS2I(2)) == 1U) {
  }
}

/* Sends n bytes and reads them back; returns false on a mismatch.*/
static bool uart_loop(SerialDriver *sdp, const char *name,
                      const SerialConfig *cfg, size_t n, const char *what) {
  uint32_t t0, us, bits, expect_us;
  size_t got, i;
  unsigned bad = 0U;
  eventflags_t flags;
  event_listener_t el;
  bool ok;

  sdStart(sdp, cfg);
  if (linked && (cfg->rx_pad != ING916_NO_PAD)) {
    (void)PINCTRL_Pull(cfg->rx_pad, PINCTRL_PULL_DOWN);
    chThdSleepMilliseconds(1);
  }
  drain(sdp);
  chEvtRegisterMaskWithFlags(chnGetEventSource(sdp), &el, EVENT_MASK(1),
                             (eventflags_t)-1);
  (void)chEvtGetAndClearFlags(&el);
  for (i = 0U; i < n; i++) {
    utx[i] = (uint8_t)(i * 7U + 3U);
  }
  memset(urx, 0, sizeof(urx));
  /* Written and read together: the queues are smaller than the data.*/
  t0 = us_now();
  {
    size_t sent = 0U;
    got = 0U;
    while ((got < n) && ((us_now() - t0) < 1000000U)) {
      if (sent < n) {
        sent += chnWriteTimeout(sdp, &utx[sent], n - sent, TIME_IMMEDIATE);
      }
      got += chnReadTimeout(sdp, &urx[got], n - got, TIME_IMMEDIATE);
    }
  }
  us = us_now() - t0;
  flags = chEvtGetAndClearFlags(&el);
  chEvtUnregister(chnGetEventSource(sdp), &el);
  for (i = 0U; i < got; i++) {
    if (urx[i] != utx[i]) {
      bad++;
    }
  }
  bits = 1U + 8U + 1U + ((cfg->lcr_h & ING916_SD_LCR_PARITY_ODD) != 0U ? 1U : 0U);
  expect_us = (uint32_t)(((uint64_t)n * bits * 1000000U) / cfg->speed);
  ok = (got == n) && (bad == 0U) && (us + 50U >= expect_us) &&
       (us < expect_us + expect_us / 10U + 2000U) &&
       ((flags & (SD_OVERRUN_ERROR | SD_PARITY_ERROR | SD_FRAMING_ERROR |
                  SD_QUEUE_FULL_ERROR)) == 0U);
  {
    bool beyond = !cfg->loopback && (cfg->speed > link_max_hz);
    chprintf(out, "%s %s %lu baud: %u/%u bytes back, %u wrong, %lu us (line %lu us), flags %04lx%s\r\n",
             name, what, (unsigned long)cfg->speed, (unsigned)got, (unsigned)n,
             bad, (unsigned long)us, (unsigned long)expect_us,
             (unsigned long)flags,
             ok ? "" : (beyond ? " (beyond the key link)" : " FAIL"));
    ok |= beyond;
  }
  sdStop(sdp);
  return ok;
}

static bool cmd_uart(void) {
  static const SerialDriver *const sds[] = {&SD1, &SD2};
  static const char *const names[] = {"SD1", "SD2"};
  bool ok = true;
  unsigned u;

  for (u = 0U; u < 2U; u++) {
    SerialDriver *sdp = (SerialDriver *)sds[u];
    SerialConfig cfg = {.speed = 115200U, .tx_pad = ING916_NO_PAD,
                        .rx_pad = ING916_NO_PAD, .lcr_h = 0U,
                        .loopback = true};

    if (!linked) {
      ok &= uart_loop(sdp, names[u], &cfg, 200U, "internal");
      cfg.speed = 1000000U;
      ok &= uart_loop(sdp, names[u], &cfg, 256U, "internal");
      cfg.speed = 9600U;
      ok &= uart_loop(sdp, names[u], &cfg, 20U, "internal");
      cfg.speed = 115200U;
      cfg.lcr_h = ING916_SD_LCR_BITS_8 | ING916_SD_LCR_PARITY_EVEN;
      ok &= uart_loop(sdp, names[u], &cfg, 100U, "internal 8E1");
      continue;
    }

    /* TX on row pad 8, RX on column pad 21, through S.*/
    cfg.loopback = false;
    cfg.tx_pad = links[0].out;
    cfg.rx_pad = links[0].in;
    cfg.speed = 9600U;
    ok &= uart_loop(sdp, names[u], &cfg, 20U, "key S");
    cfg.speed = 115200U;
    ok &= uart_loop(sdp, names[u], &cfg, 200U, "key S");
    cfg.lcr_h = ING916_SD_LCR_BITS_8 | ING916_SD_LCR_PARITY_EVEN;
    ok &= uart_loop(sdp, names[u], &cfg, 100U, "key S 8E1");
    cfg.lcr_h = 0U;
    cfg.speed = 460800U;
    ok &= uart_loop(sdp, names[u], &cfg, 200U, "key S");
    cfg.speed = 1000000U;
    ok &= uart_loop(sdp, names[u], &cfg, 256U, "key S");
  }
  return ok;
}

/*===========================================================================*/
/* spi                                                                       */
/*===========================================================================*/

static uint8_t stx[1024], srx[1024];

static bool spi_case(SPIDriver *spip, const char *name, SPIConfig *cfg,
                     size_t n, const char *what) {
  uint32_t fb = cfg->frame_bits == 0U ? 8U : cfg->frame_bits;
  size_t fs = fb <= 8U ? 1U : (fb <= 16U ? 2U : 4U);
  uint32_t mask = fb == 32U ? 0xFFFFFFFFU : ((1U << fb) - 1U);
  uint32_t t0, us, line_us;
  size_t i;
  unsigned bad = 0U;
  msg_t msg;
  bool ok;

  for (i = 0U; i < n * fs; i++) {
    stx[i] = (uint8_t)(i * 13U + 5U);
  }
  memset(srx, 0, sizeof(srx));
  msg = spiStart(spip, cfg);
  if (linked && (cfg->miso_pad != ING916_NO_PAD)) {
    (void)PINCTRL_Pull(cfg->miso_pad, PINCTRL_PULL_DOWN);
  }
  t0 = us_now();
  if (msg == HAL_RET_SUCCESS) {
    msg = spiExchange(spip, n, stx, srx);
  }
  us = us_now() - t0;
  for (i = 0U; (cfg->miso_pad != ING916_NO_PAD) && (i < n); i++) {
    uint32_t a, b;
    if (fs == 1U) {
      a = stx[i]; b = srx[i];
    }
    else if (fs == 2U) {
      a = ((uint16_t *)(void *)stx)[i]; b = ((uint16_t *)(void *)srx)[i];
    }
    else {
      a = ((uint32_t *)(void *)stx)[i]; b = ((uint32_t *)(void *)srx)[i];
    }
    if ((a & mask) != (b & mask)) {
      if (bad == 0U) {
        chprintf(out, "  first bad frame %u: sent %08lx got %08lx\r\n",
                 (unsigned)i, (unsigned long)a, (unsigned long)b);
      }
      bad++;
    }
  }
  line_us = (uint32_t)(((uint64_t)n * fb * 1000000U) / cfg->sck_hz);
  ok = (msg == MSG_OK) && (bad == 0U) && (us + 20U >= line_us) &&
       (us < line_us * 3U + 2000U);
  {
    bool beyond = (cfg->miso_pad != ING916_NO_PAD) && (msg == MSG_OK) &&
                  (cfg->sck_hz > link_max_hz);
    chprintf(out, "%s %s %lu Hz %lu-bit mode %u: %u frames, %u wrong, %lu us (line %lu us)%s\r\n",
             name, what, (unsigned long)cfg->sck_hz, (unsigned long)fb,
             (unsigned)cfg->mode, (unsigned)n, bad, (unsigned long)us,
             (unsigned long)line_us,
             ok ? "" : (beyond ? " (beyond the key link)" : " FAIL"));
    ok |= beyond;
  }
  return ok;
}

static bool cmd_spi(void) {
  static const struct {
    SPIDriver   *spip;
    const char  *name;
    io_source_t sck;
  } spis[] = {{&SPID1, "SPID1", IO_SOURCE_SPI0_CLK_OUT},
              {&SPID2, "SPID2", IO_SOURCE_SPI1_CLK_OUT}};
  bool ok = true;
  unsigned u;

  for (u = 0U; u < 2U; u++) {
    SPIDriver *spip = spis[u].spip;
    const char *name = spis[u].name;
    uint8_t sck = pad_for(spis[u].sck, ING916_NO_PAD);
    SPIConfig cfg;
    uint32_t r;
    size_t i;
    unsigned bad;

    memset(&cfg, 0, sizeof(cfg));
    if (sck == ING916_NO_PAD) {
      chprintf(out, "%s: no free pad for SCK FAIL\r\n", name);
      ok = false;
      continue;
    }
    cfg.sck_pad = sck;
    cfg.mosi_pad = ING916_NO_PAD;
    cfg.miso_pad = ING916_NO_PAD;
    if (!linked) {
      /* Completion and timing, and transfers longer than one command.*/
      chprintf(out, "%s: SCK pad %u, no MISO\r\n", name, (unsigned)sck);
      cfg.sck_hz = 24000000U;
      ok &= spi_case(spip, name, &cfg, 1000U, "exchange");
      cfg.sck_hz = 1000000U;
      ok &= spi_case(spip, name, &cfg, 600U, "exchange");
      cfg.sck_hz = 6000000U;
      cfg.frame_bits = 32U;
      ok &= spi_case(spip, name, &cfg, 200U, "exchange");
      cfg.frame_bits = 0U;
      (void)spiStart(spip, &cfg);
      r = (uint32_t)spiSend(spip, 700U, stx);
      r |= (uint32_t)spiReceive(spip, 700U, srx);
      r |= (uint32_t)spiIgnore(spip, 50U);
      chprintf(out, "%s send/receive/ignore: %s%s\r\n", name,
               r == MSG_OK ? "ok" : "error", r == MSG_OK ? "" : " FAIL");
      ok &= r == MSG_OK;

      /* A pad the pin controller refuses: start fails, from running and
         from stopped, and a good start follows.*/
      cfg.mosi_pad = 20U;
      r = (uint32_t)spiStart(spip, &cfg);
      cfg.mosi_pad = ING916_NO_PAD;
      cfg.miso_pad = 20U;
      spiStop(spip);
      r = (r == (uint32_t)HAL_RET_CONFIG_ERROR) &&
          (spiStart(spip, &cfg) == HAL_RET_CONFIG_ERROR) &&
          (spip->state == SPI_STOP) ? 1U : 0U;
      cfg.miso_pad = ING916_NO_PAD;
      r &= spiStart(spip, &cfg) == HAL_RET_SUCCESS ? 1U : 0U;
      r &= spiIgnore(spip, 10U) == MSG_OK ? 1U : 0U;
      chprintf(out, "%s refused pads: %s\r\n", name, r != 0U ? "start fails" : "FAIL");
      ok &= r != 0U;
      spiStop(spip);
      continue;
    }

    /* MOSI on row pad 8, MISO on column pad 21, through S.*/
    cfg.mosi_pad = links[0].out;
    cfg.miso_pad = links[0].in;
    chprintf(out, "%s: SCK pad %u, MOSI pad %u, MISO pad %u\r\n", name,
             (unsigned)sck, (unsigned)cfg.mosi_pad, (unsigned)cfg.miso_pad);
    cfg.sck_hz = 100000U;
    ok &= spi_case(spip, name, &cfg, 600U, "exchange");
    cfg.frame_bits = 16U;
    cfg.mode = ING916_SPI_MODE3;
    ok &= spi_case(spip, name, &cfg, 100U, "exchange");
    cfg.frame_bits = 32U;
    cfg.mode = ING916_SPI_MODE1;
    cfg.lsb_first = true;
    ok &= spi_case(spip, name, &cfg, 50U, "exchange lsb");
    cfg.frame_bits = 12U;
    cfg.mode = ING916_SPI_MODE2;
    cfg.lsb_first = false;
    ok &= spi_case(spip, name, &cfg, 100U, "exchange");
    cfg.frame_bits = 0U;
    cfg.mode = ING916_SPI_MODE0;
    cfg.sck_hz = 500000U;
    ok &= spi_case(spip, name, &cfg, 600U, "exchange");
    cfg.sck_hz = 2000000U;
    ok &= spi_case(spip, name, &cfg, 600U, "exchange");
    cfg.sck_hz = 6000000U;
    ok &= spi_case(spip, name, &cfg, 600U, "exchange");

    /* Receive sends ones, which come back; then a polled frame.*/
    cfg.sck_hz = 100000U;
    (void)spiStart(spip, &cfg);
    (void)PINCTRL_Pull(cfg.miso_pad, PINCTRL_PULL_DOWN);
    r = (uint32_t)spiSend(spip, 100U, stx);
    memset(srx, 0, sizeof(srx));
    r |= (uint32_t)spiReceive(spip, 100U, srx);
    for (i = 0U, bad = 0U; i < 100U; i++) {
      bad += srx[i] != 0xFFU ? 1U : 0U;
    }
    r |= (uint32_t)spiIgnore(spip, 50U);
    chprintf(out, "%s send/receive/ignore: %s, %u received bytes not 0xFF%s\r\n",
             name, r == MSG_OK ? "ok" : "error", bad,
             ((r == MSG_OK) && (bad == 0U)) ? "" : " FAIL");
    ok &= (r == MSG_OK) && (bad == 0U);
    r = spiPolledExchange(spip, 0xA5U);
    chprintf(out, "%s polled: sent a5 got %02lx%s\r\n", name,
             (unsigned long)r, r == 0xA5U ? "" : " FAIL");
    ok &= r == 0xA5U;
    spiStop(spip);
  }
  return ok;
}

/*===========================================================================*/
/* pwm                                                                       */
/*===========================================================================*/

static bool pwm_check(const char *name, const char *what, uint8_t pad,
                      uint32_t want_pm, uint32_t want_hz) {
  if (pad == ING916_NO_PAD) {
    return true;
  }
  /* A new width or period may wait for the running period to end.*/
  chThdSleepMilliseconds(5);
  uint32_t pm, hz;
  bool ok;

  sample_pad(pad, 30U, &pm, &hz);
  ok = (pm + 20U >= want_pm) && (pm <= want_pm + 20U) &&
       ((want_hz == 0U) ? (hz == 0U) :
        ((hz + want_hz / 50U >= want_hz) && (hz <= want_hz + want_hz / 50U)));
  chprintf(out, "%s %s: high %lu.%lu %%, %lu Hz (want %lu.%lu %%, %lu Hz)%s\r\n",
           name, what, (unsigned long)(pm / 10U), (unsigned long)(pm % 10U),
           (unsigned long)hz, (unsigned long)(want_pm / 10U),
           (unsigned long)(want_pm % 10U), (unsigned long)want_hz,
           ok ? "" : " FAIL");
  return ok;
}

static bool cmd_pwm(void) {
  static const struct {
    PWMDriver   *pwmp;
    const char  *name;
    io_source_t a, b;
  } pwms[] = {{&PWMD1, "PWMD1", IO_SOURCE_PWM0_A, IO_SOURCE_PWM0_B},
              {&PWMD2, "PWMD2", IO_SOURCE_PWM1_A, IO_SOURCE_PWM1_B},
              {&PWMD3, "PWMD3", IO_SOURCE_PWM2_A, IO_SOURCE_PWM2_B}};
  bool ok = true;
  unsigned u;

  for (u = 0U; linked && (u < 3U); u++) {
    PWMDriver *pwmp = pwms[u].pwmp;
    const char *name = pwms[u].name;
    /* A on row pad 8, read on pad 21 (S); B on row pad 7 where it can go,
       read on pad 22 (E).*/
    uint8_t pa = links[0].in;
    uint8_t pb = PINCTRL_SetPadMux(links[1].out, pwms[u].b) == 0 ?
                 links[1].in : ING916_NO_PAD;
    PWMConfig cfg;

    (void)PINCTRL_SetPadMux(links[1].out, IO_SOURCE_GPIO);
    memset(&cfg, 0, sizeof(cfg));
    chprintf(out, "%s: A on pad %u, B %s\r\n", name,
             (unsigned)links[0].out, pb != ING916_NO_PAD ? "on pad 7" : "on no pad");
    cfg.frequency = 2000000U;
    cfg.period = 2000U;
    cfg.channels[0].mode = PWM_OUTPUT_ACTIVE_HIGH;
    cfg.pad_a = links[0].out;
    cfg.pad_b = pb != ING916_NO_PAD ? links[1].out : ING916_NO_PAD;
    if (pwmStart(pwmp, &cfg) != HAL_RET_SUCCESS) {
      chprintf(out, "%s: start failed FAIL\r\n", name);
      ok = false;
      continue;
    }
    ok &= pwm_check(name, "idle A", pa, 0U, 0U);
    ok &= pwm_check(name, "idle B", pb, 1000U, 0U);
    pwmEnableChannel(pwmp, 0U, 500U);
    ok &= pwm_check(name, "1 kHz 25% A", pa, 250U, 1000U);
    ok &= pwm_check(name, "1 kHz 25% B", pb, 750U, 1000U);
    pwmEnableChannel(pwmp, 0U, PWM_PERCENTAGE_TO_WIDTH(pwmp, 9000U));
    ok &= pwm_check(name, "1 kHz 90% A", pa, 900U, 1000U);
    pwmEnableChannel(pwmp, 0U, 0U);
    ok &= pwm_check(name, "width 0 A", pa, 0U, 0U);
    pwmEnableChannel(pwmp, 0U, 2000U);
    ok &= pwm_check(name, "width = period A", pa, 1000U, 0U);
    pwmChangePeriod(pwmp, 500U);
    pwmEnableChannel(pwmp, 0U, 250U);
    ok &= pwm_check(name, "4 kHz 50% A", pa, 500U, 4000U);
    pwmDisableChannel(pwmp, 0U);
    ok &= pwm_check(name, "disabled A", pa, 0U, 0U);
    pwmStop(pwmp);

    cfg.channels[0].mode = PWM_OUTPUT_ACTIVE_LOW;
    (void)pwmStart(pwmp, &cfg);
    ok &= pwm_check(name, "active-low idle A", pa, 1000U, 0U);
    pwmEnableChannel(pwmp, 0U, 500U);
    ok &= pwm_check(name, "active-low 25% A", pa, 750U, 1000U);
    pwmStop(pwmp);

    cfg.channels[0].mode = PWM_OUTPUT_ACTIVE_HIGH;
    cfg.frequency = ING916_PWM_FREQ_32K;
    cfg.period = 32U;
    (void)pwmStart(pwmp, &cfg);
    pwmEnableChannel(pwmp, 0U, 8U);
    ok &= pwm_check(name, "32k / 32, 25% A", pa, 250U, rt_hz != 0U ? rt_hz / 32U : 1000U);
    /* Small counts: an off-by-one in the period or the comparison shows.*/
    pwmChangePeriod(pwmp, 4U);
    pwmEnableChannel(pwmp, 0U, 1U);
    ok &= pwm_check(name, "32k / 4, width 1 A", pa, 250U, rt_hz != 0U ? rt_hz / 4U : 8000U);
    pwmEnableChannel(pwmp, 0U, 3U);
    ok &= pwm_check(name, "32k / 4, width 3 A", pa, 750U, rt_hz != 0U ? rt_hz / 4U : 8000U);
    pwmChangePeriod(pwmp, 2U);
    pwmEnableChannel(pwmp, 0U, 1U);
    ok &= pwm_check(name, "32k / 2, width 1 A", pa, 500U, rt_hz != 0U ? rt_hz / 2U : 16000U);
    pwmStop(pwmp);
  }

  /* The block clock is shared.*/
  {
    PWMConfig c1, c2;
    msg_t m;

    memset(&c1, 0, sizeof(c1));
    c1.frequency = 2000000U;
    c1.period = 100U;
    c1.pad_a = ING916_NO_PAD;
    c1.pad_b = ING916_NO_PAD;
    c2 = c1;
    c2.frequency = 4000000U;
    (void)pwmStart(&PWMD1, &c1);
    m = pwmStart(&PWMD2, &c2);
    chprintf(out, "second driver at another clock: %s%s\r\n",
             m == HAL_RET_SUCCESS ? "accepted" : "refused",
             m == HAL_RET_SUCCESS ? " FAIL" : "");
    ok &= m != HAL_RET_SUCCESS;
    if (m == HAL_RET_SUCCESS) {
      pwmStop(&PWMD2);
    }
    m = pwmStart(&PWMD2, &c1);
    chprintf(out, "second driver at the same clock: %s%s\r\n",
             m == HAL_RET_SUCCESS ? "accepted" : "refused",
             m == HAL_RET_SUCCESS ? "" : " FAIL");
    ok &= m == HAL_RET_SUCCESS;
    pwmStop(&PWMD2);

    /* A refused pad fails the start and lets go of the block: PWMD1 alone
       can then change the clock.*/
    c2 = c1;
    c2.pad_a = 20U;
    m = pwmStart(&PWMD2, &c2);
    chprintf(out, "refused pad: %s%s\r\n",
             m == HAL_RET_SUCCESS ? "accepted" : "start fails",
             m == HAL_RET_SUCCESS ? " FAIL" : "");
    ok &= (m != HAL_RET_SUCCESS) && (PWMD2.state == PWM_STOP);
    c2 = c1;
    c2.frequency = 4000000U;
    m = pwmStart(&PWMD1, &c2);
    chprintf(out, "restart at another clock, alone: %s%s\r\n",
             m == HAL_RET_SUCCESS ? "accepted" : "refused",
             m == HAL_RET_SUCCESS ? "" : " FAIL");
    ok &= m == HAL_RET_SUCCESS;
    pwmStop(&PWMD1);
  }
  return ok;
}

/*===========================================================================*/
/* i2c                                                                       */
/*===========================================================================*/

static bool i2c_nack(I2CDriver *i2cp, const char *name, uint32_t hz,
                     const char *what, size_t tx, size_t rx) {
  static const uint8_t txb[4] = {0x00, 0x11, 0x22, 0x33};
  uint8_t rxb[4];
  uint32_t t0, us, expect;
  msg_t m;
  i2cflags_t e;
  bool ok;

  t0 = us_now();
  if (tx != 0U) {
    m = i2cMasterTransmitTimeout(i2cp, 0x50U, txb, tx, rx != 0U ? rxb : NULL,
                                 rx, TIME_MS2I(50));
  }
  else {
    m = i2cMasterReceiveTimeout(i2cp, 0x50U, rxb, rx, TIME_MS2I(50));
  }
  us = us_now() - t0;
  e = i2cGetErrors(i2cp);
  /* Start, 9 address clocks, stop: about 10 SCL periods.*/
  expect = 10000000U / hz;
  ok = (m == MSG_RESET) && (e == I2C_ACK_FAILURE) && (us + 10U >= expect * 8U / 10U) &&
       (us <= expect * 2U + 200U);
  chprintf(out, "%s %lu Hz %s to an empty bus: %s, errors %02lx, %lu us (about %lu)%s\r\n",
           name, (unsigned long)hz, what,
           m == MSG_OK ? "ok" : (m == MSG_RESET ? "error" : "timeout"),
           (unsigned long)e, (unsigned long)us, (unsigned long)expect,
           ok ? "" : " FAIL");
  if (m == MSG_TIMEOUT) {
    i2cStop(i2cp);
  }
  return ok;
}

static bool cmd_i2c(void) {
  static const struct {
    I2CDriver   *i2cp;
    const char  *name;
    io_source_t scl, sda;
  } i2cs[] = {{&I2CD1, "I2CD1", IO_SOURCE_I2C0_SCL_OUT, IO_SOURCE_I2C0_SDA_OUT},
              {&I2CD2, "I2CD2", IO_SOURCE_I2C1_SCL_OUT, IO_SOURCE_I2C1_SDA_OUT}};
  static const uint32_t speeds[] = {100000U, 400000U, 1000000U};
  bool ok = true;
  unsigned u, s;

  for (u = 0U; u < 2U; u++) {
    I2CDriver *i2cp = i2cs[u].i2cp;
    const char *name = i2cs[u].name;
    uint8_t scl = pad_for(i2cs[u].scl, ING916_NO_PAD);
    uint8_t sda = pad_for(i2cs[u].sda, scl);
    I2CConfig cfg = {.clock_speed = 100000U, .scl_pad = scl, .sda_pad = sda};
    uint8_t b = 0U;
    msg_t m;

    if ((scl == ING916_NO_PAD) || (sda == ING916_NO_PAD)) {
      chprintf(out, "%s: no free pads FAIL\r\n", name);
      ok = false;
      continue;
    }
    chprintf(out, "%s: SCL pad %u, SDA pad %u (no device: only NACKs)\r\n",
             name, (unsigned)scl, (unsigned)sda);
    for (s = 0U; s < 3U; s++) {
      cfg.clock_speed = speeds[s];
      i2cStart(i2cp, &cfg);
      chprintf(out, "%s lines idle: SCL %u SDA %u\r\n", name,
               (unsigned)((i2cp->i2c->Status >> 13) & 1U),
               (unsigned)((i2cp->i2c->Status >> 14) & 1U));
      ok &= i2c_nack(i2cp, name, speeds[s], "write 1", 1U, 0U);
      ok &= i2c_nack(i2cp, name, speeds[s], "read 2", 0U, 2U);
      ok &= i2c_nack(i2cp, name, speeds[s], "write 1 read 2", 1U, 2U);
      i2cStop(i2cp);
    }

    /* SDA held low: the bus never frees.*/
    cfg.clock_speed = 100000U;
    i2cStart(i2cp, &cfg);
    (void)PINCTRL_Pull(sda, PINCTRL_PULL_DOWN);
    chThdSleepMilliseconds(2);
    m = i2cMasterTransmitTimeout(i2cp, 0x50U, &b, 1U, NULL, 0U, TIME_MS2I(20));
    chprintf(out, "%s with SDA pulled low: %s, errors %02lx%s\r\n", name,
             m == MSG_OK ? "ok" : (m == MSG_RESET ? "error" : "timeout"),
             (unsigned long)i2cGetErrors(i2cp), m != MSG_OK ? "" : " FAIL");
    ok &= m != MSG_OK;
    i2cStop(i2cp);
    i2cStart(i2cp, &cfg);
    ok &= i2c_nack(i2cp, name, 100000U, "write 1 after restart", 1U, 0U);
    i2cStop(i2cp);
  }
  return ok;
}

/*===========================================================================*/
/* efl                                                                       */
/*===========================================================================*/

/* How long flash operations hold up interrupts, on sector 0 of the settings
   window (0x02069000): used by neither the stock firmware (its settings
   start at 0x0206a000) nor QMK (its 16 KB of wear leveling are the window's
   last four sectors). A 10 kHz timer interrupt notes the longest gap
   between its calls.*/
static volatile uint32_t efl_calls, efl_last_us, efl_max_gap_us;

static void efl_gpt_cb(GPTDriver *gptp) {
  uint32_t now = us_now();

  (void)gptp;
  if ((efl_calls != 0U) && ((now - efl_last_us) > efl_max_gap_us)) {
    efl_max_gap_us = now - efl_last_us;
  }
  efl_last_us = now;
  efl_calls++;
}

typedef enum {EFL_ERASE, EFL_PROGRAM} efl_op_t;

static bool efl_step(BaseFlash *f, efl_op_t op, const char *what,
                     const uint8_t *data, size_t n) {
  uint32_t t0, us, calls, wait;
  systime_t s0, ticks;
  flash_error_t e;

  chSysLock();
  efl_calls = 0U;
  efl_max_gap_us = 0U;
  chSysUnlock();
  chThdSleepMilliseconds(2);
  calls = efl_calls;
  s0 = chVTGetSystemTimeX();
  t0 = us_now();
  if (op == EFL_ERASE) {
    e = flashStartEraseSector(f, 0U);
    while (e == FLASH_NO_ERROR) {
      e = flashQueryErase(f, &wait);
      if (e != FLASH_BUSY_ERASING) {
        break;
      }
    }
  }
  else {
    e = flashProgram(f, 200U, n, data);
  }
  us = us_now() - t0;
  ticks = chTimeDiffX(s0, chVTGetSystemTimeX());
  calls = efl_calls - calls;
  chThdSleepMilliseconds(2);
  chprintf(out, "%s: %s, %lu us; system ticks %lu (expected %lu); timer interrupts %lu (expected %lu), longest gap %lu us\r\n",
           what, e == FLASH_NO_ERROR ? "ok" : "error", (unsigned long)us,
           (unsigned long)ticks,
           (unsigned long)(((uint64_t)us * CH_CFG_ST_FREQUENCY) / 1000000U),
           (unsigned long)calls, (unsigned long)(us / 100U),
           (unsigned long)efl_max_gap_us);
  return e == FLASH_NO_ERROR;
}

static bool cmd_efl(void) {
  static const GPTConfig gcfg = {.frequency = 2000000U, .callback = efl_gpt_cb};
  static uint8_t data[256];
  BaseFlash *f = (BaseFlash *)&EFLD1;
  const flash_descriptor_t *desc;
  bool ok = true;
  size_t i;

  eflStart(&EFLD1, NULL);
  desc = flashGetDescriptor(f);
  if (desc->address != (uint8_t *)0x02069000U) {
    chprintf(out, "settings window not at 0x02069000 FAIL\r\n");
    return false;
  }
  for (i = 0U; i < sizeof(data); i++) {
    data[i] = (uint8_t)(i * 7U + 1U);
  }
  gptStart(&GPTD3, &gcfg);
  gptStartContinuous(&GPTD3, 200U);
  ok &= efl_step(f, EFL_ERASE, "erase 0x02069000", NULL, 0U);
  ok &= flashVerifyErase(f, 0U) == FLASH_NO_ERROR;
  ok &= efl_step(f, EFL_PROGRAM, "program 256 bytes across a page", data,
                 sizeof(data));
  ok &= memcmp(desc->address + 200U, data, sizeof(data)) == 0;
  ok &= efl_step(f, EFL_ERASE, "erase again", NULL, 0U);
  ok &= flashVerifyErase(f, 0U) == FLASH_NO_ERROR;
  gptStopTimer(&GPTD3);
  gptStop(&GPTD3);
  eflStop(&EFLD1);
  return ok;
}

/*===========================================================================*/
/* ds: the platform's power saving (ing916_power.c)                          */
/*===========================================================================*/

/* Key S joins row pad 8 to column pad 21: with the row high, it wakes the
   chip from deep sleep.*/
#define DS_WAKE_ROW                 8U
#define DS_WAKE_COL                 21U
#define DS_SLEEP_MS                 1000U

static volatile uint32_t ds_app_wakeups, ds_app_aborts;

/* Trace of the power saving (ING916_POWER_TRACE, see cfg/chconf.h), in
   .ram0, which start-up doesn't clear: if the chip hangs, the trace may
   survive the reset that brings it back ("dst" prints the one found at
   boot). No timestamps: platform calls may not work inside the sleep.*/
#define DS_TRACE_MAGIC              0x44535452U     /* "DSTR"*/
#define DS_TRACE_LEN                128U

typedef struct {
  uint32_t magic, count, boots;
  struct {
    uint32_t point, value;
  } e[DS_TRACE_LEN];
} ds_trace_t;

static volatile ds_trace_t ds_tr __attribute__((section(".ram0")));
static ds_trace_t ds_tr_prev;
static bool ds_tr_found;

void ds_trace(uint32_t point, uint32_t value) {
  uint32_t i = ds_tr.count % DS_TRACE_LEN;

  ds_tr.e[i].point = point;
  ds_tr.e[i].value = value;
  ds_tr.count++;
}

/* At boot: keeps what the last run left, starts a new trace.*/
static void ds_trace_boot(void) {
  uint32_t boots = 0U;

  if (ds_tr.magic == DS_TRACE_MAGIC) {
    memcpy(&ds_tr_prev, (const void *)&ds_tr, sizeof ds_tr_prev);
    ds_tr_found = true;
    boots = ds_tr.boots;
  }
  memset((void *)&ds_tr, 0, sizeof ds_tr);
  ds_tr.boots = boots + 1U;
  ds_tr.magic = DS_TRACE_MAGIC;
}

static void cmd_dst(void) {
  static const char *const names[] = {
    "?", "suppress", "planned", "pre_sleep", "query", "allowed",
    "post_sleep", "wakeup", "restored", "awake", "resumed", "app_prepare",
    "app_wakeup", "run_start", "run_end"
  };
  const ds_trace_t *t = &ds_tr_prev;
  uint32_t i, first, n;

  if (!ds_tr_found) {
    chprintf(out, "dst: no trace from the last run (RAM not kept)\r\n");
    return;
  }
  n = t->count < DS_TRACE_LEN ? t->count : DS_TRACE_LEN;
  first = t->count - n;
  chprintf(out, "dst: boot %lu, %lu points, the last %lu:\r\n",
           (unsigned long)t->boots, (unsigned long)t->count, (unsigned long)n);
  for (i = first; i < t->count; i++) {
    uint32_t p = t->e[i % DS_TRACE_LEN].point;

    chprintf(out, "%lu %s %lu\r\n", (unsigned long)i,
             names[p < (sizeof names / sizeof names[0]) ? p : 0U],
             (unsigned long)t->e[i % DS_TRACE_LEN].value);
    if ((i % 16U) == 15U) {
      chThdSleepMilliseconds(10);
    }
  }
}

static bool ds_prepare(void) {

  ds_trace(11U, 0U);
  return true;
}

static void ds_wakeup(bool slept) {

  ds_trace(12U, slept ? 1U : 0U);
  if (slept) {
    ds_app_wakeups++;
  }
  else {
    ds_app_aborts++;
  }
}

static const ing916_power_config_t ds_light_cfg = {NULL, NULL};
static const ing916_power_config_t ds_deep_cfg  = {ds_prepare, ds_wakeup};

static struct {
  bool                  valid, deep, usb_back;
  uint32_t              seconds, os_ms, real_ms;
  uint32_t              min_us, max_us;
  uint64_t              sum_us;
  uint32_t              base_us;        /* Mean sleep without power saving.*/
  uint32_t              app_wakeups, app_aborts;
  ing916_power_stats_t  st;
} ds_res;

/* Checkpoints written to flash (sector 0x02069000, the settings window's
   unused first sector), read back with "dsf": they survive a USB that no
   longer answers and the fallback to the bootloader. Record 0 is the
   start, 1..14 one per sleep, 15 the end.*/
#define DS_MAGIC                    0x44535231U     /* "DSR1"*/
#define DS_RECORDS                  16U

typedef struct {
  uint32_t              magic, index, deep, reduce;
  uint32_t              os_ms, real_ms, usb_state, usb_irq;
  uint32_t              hclk, st_ctrl, st_load, last_us;
  ing916_power_stats_t  st;
} ds_record_t;

static bool ds_reduce;

static void ds_checkpoint(uint32_t index, systime_t t0, uint64_t u0,
                          uint32_t last_us) {
  static ds_record_t r;
  BaseFlash *f = (BaseFlash *)&EFLD1;
  uint32_t wait;

  if (index >= DS_RECORDS) {
    return;
  }
  memset(&r, 0xFF, sizeof r);
  r.magic     = DS_MAGIC;
  r.index     = index;
  r.deep      = ds_res.deep ? 1U : 0U;
  r.reduce    = ds_reduce ? 1U : 0U;
  r.os_ms     = (uint32_t)TIME_I2MS(chVTTimeElapsedSinceX(t0));
  r.real_ms   = (uint32_t)((platform_get_us_time() - u0) / 1000U);
  r.usb_state = (uint32_t)USBD1.state;
  r.usb_irq   = NVIC_GetEnableIRQ((IRQn_Type)ing916IrqNumber(PLATFORM_CB_IRQ_USB));
  r.hclk      = SYSCTRL_GetHClk();
  r.st_ctrl   = SysTick->CTRL;
  r.st_load   = SysTick->LOAD;
  r.last_us   = last_us;
  ing916PowerGetStats(&r.st, false);

  eflStart(&EFLD1, NULL);
  if (index == 0U) {
    if (flashStartEraseSector(f, 0U) == FLASH_NO_ERROR) {
      while (flashQueryErase(f, &wait) == FLASH_BUSY_ERASING) {
      }
    }
  }
  (void)flashProgram(f, index * 256U, sizeof r, (const uint8_t *)&r);
  eflStop(&EFLD1);
}

static void ds_print_stats(const ing916_power_stats_t *st) {

  chprintf(out, "  idles %lu short %lu refused %lu sleeps %lu expired %lu overruns %lu\r\n",
           (unsigned long)st->idles, (unsigned long)st->short_waits,
           (unsigned long)st->refused, (unsigned long)st->sleeps,
           (unsigned long)st->expired, (unsigned long)st->overruns);
  chprintf(out, "  systick after the last sleep: ctrl 0x%lx load %lu val %lu; rt clock %lu Hz\r\n",
           (unsigned long)st->st_ctrl, (unsigned long)st->st_load,
           (unsigned long)st->st_val,
           (unsigned long)(st->cali != 0U ? (uint32_t)(65536000000ULL / st->cali) : 0U));
  chprintf(out, "  ticks planned %lu slept %lu (max %lu), %lu ms asleep\r\n",
           (unsigned long)st->ticks_planned, (unsigned long)st->ticks_slept,
           (unsigned long)st->max_ticks,
           (unsigned long)(st->us_slept / 1000U));
  chprintf(out, "  queries %lu allowed %lu deep %lu aborted %lu irqs lost %lu core %lu\r\n",
           (unsigned long)st->queries, (unsigned long)st->allowed,
           (unsigned long)st->deep_sleeps, (unsigned long)st->aborted,
           (unsigned long)st->irqs_lost, (unsigned long)st->core_lost);
  chprintf(out, "  core changed 0x%lx, irqs lost 0x%lx\r\n",
           (unsigned long)st->core_changed, (unsigned long)st->irqs_lost_mask);
  chprintf(out, "  wake gpio 0x%08lx%08lx other 0x%lx, CguCfg changed 0x%02lx, "
           "hclk %lu -> %lu\r\n",
           (unsigned long)(st->wake_gpio >> 32),
           (unsigned long)(st->wake_gpio & 0xFFFFFFFFU),
           (unsigned long)st->wake_other, (unsigned long)st->cgu_changed,
           (unsigned long)st->hclk_before, (unsigned long)st->hclk_after);
}

static void cmd_dsf(void) {
  const ds_record_t *r = (const ds_record_t *)0x02069000U;
  unsigned i;

  for (i = 0U; i < DS_RECORDS; i++, r = (const ds_record_t *)((const uint8_t *)r + 256U)) {
    if (r->magic != DS_MAGIC) {
      continue;
    }
    chprintf(out, "#%lu %s%s: os %lu ms real %lu ms, last sleep %lu us, usb state %lu irq %lu, "
             "hclk %lu, systick ctrl 0x%lx load %lu\r\n",
             (unsigned long)r->index, r->deep ? "deep" : "light",
             r->reduce ? " reduce" : "",
             (unsigned long)r->os_ms, (unsigned long)r->real_ms,
             (unsigned long)r->last_us, (unsigned long)r->usb_state,
             (unsigned long)r->usb_irq, (unsigned long)r->hclk,
             (unsigned long)r->st_ctrl, (unsigned long)r->st_load);
    ds_print_stats(&r->st);
    chThdSleepMilliseconds(20);
  }
  chprintf(out, "dsf done\r\n");
}

/* Sleeps for "seconds" with power saving on, DS_SLEEP_MS at a time, and
   measures each sleep with the platform's clock.*/
static void ds_run(const ing916_power_config_t *cfg, uint32_t seconds) {
  systime_t t0;
  uint64_t u0;
  uint32_t i, n = (seconds * 1000U) / DS_SLEEP_MS;

  ds_res.min_us = UINT32_MAX;
  ds_res.max_us = 0U;
  ds_res.sum_us = 0U;
  ds_res.base_us = 0U;
  ds_app_wakeups = 0U;
  ds_app_aborts = 0U;
  ing916PowerGetStats(&ds_res.st, true);

  t0 = chVTGetSystemTime();
  u0 = platform_get_us_time();
  ds_checkpoint(0U, t0, u0, 0U);
  ds_trace(13U, cfg == &ds_deep_cfg ? 1U : 0U);
  if (!ds_reduce) {
    platform_config(PLATFORM_CFG_AUTO_REDUCE_CLOCK_FREQ, PLATFORM_CFG_DISABLE);
  }
  if (cfg != NULL) {
    ing916PowerStart(cfg);
  }
  for (i = 0U; i < n; i++) {
    uint64_t a = platform_get_us_time();
    uint32_t d;

    chThdSleepMilliseconds(DS_SLEEP_MS);
    d = (uint32_t)(platform_get_us_time() - a);
    if (d < ds_res.min_us) {
      ds_res.min_us = d;
    }
    if (d > ds_res.max_us) {
      ds_res.max_us = d;
    }
    ds_res.sum_us += d;
    ds_checkpoint(1U + i, t0, u0, d);
  }
  ing916PowerStop();
  ds_trace(14U, 0U);
  platform_config(PLATFORM_CFG_AUTO_REDUCE_CLOCK_FREQ, PLATFORM_CFG_ENABLE);
  ds_res.os_ms   = (uint32_t)TIME_I2MS(chVTTimeElapsedSinceX(t0));
  ds_res.real_ms = (uint32_t)((platform_get_us_time() - u0) / 1000U);
  ing916PowerGetStats(&ds_res.st, false);
  ds_res.app_wakeups = ds_app_wakeups;
  ds_res.app_aborts  = ds_app_aborts;
  ds_res.seconds = seconds;
  ds_res.valid = true;
  ds_checkpoint(DS_RECORDS - 1U, t0, u0, 0U);
}

static bool ds_report(void) {
  const ing916_power_stats_t *st = &ds_res.st;
  int32_t drift, allow;
  uint32_t expect, n;
  bool ok = true;

  if (!ds_res.valid) {
    chprintf(out, "ds: no results\r\n");
    return false;
  }
  /* The system tick counts the RC clock, a little off 32768 Hz: the sleeps
     are compared with the same sleeps without power saving, measured just
     before. The flash checkpoints stop the tick (an erase for about 19 ms),
     so the drift is checked over the sleeps only.*/
  n = (ds_res.seconds * 1000U) / DS_SLEEP_MS;
  expect = ds_res.base_us != 0U ? ds_res.base_us : DS_SLEEP_MS * 1000U;
  drift = (int32_t)((int64_t)ds_res.sum_us - ((int64_t)n * expect));
  /* Allowed: 0.5 ms a second, and 0.3 ms per deep sleep (each one loses
     35..170 us, measured on the GMK68).*/
  allow = (int32_t)((500U * n) + (300U * st->deep_sleeps));
  chprintf(out, "ds %s %lu s: os %lu ms, real %lu ms (flash writes included)\r\n",
           ds_res.deep ? "deep" : (ds_res.base_us != 0U ? "light" : "off"),
           (unsigned long)ds_res.seconds,
           (unsigned long)ds_res.os_ms, (unsigned long)ds_res.real_ms);
  chprintf(out, "  %lu ms sleeps took %lu..%lu us (%lu without power saving), "
           "%ld us off in all%s\r\n",
           (unsigned long)DS_SLEEP_MS, (unsigned long)ds_res.min_us,
           (unsigned long)ds_res.max_us, (unsigned long)expect, (long)drift,
           ((ds_res.min_us + 2000U < expect) || (ds_res.max_us > expect + 2000U) ||
            (drift < -allow) || (drift > allow)) ? " FAIL" : "");
  ok &= (ds_res.min_us + 2000U >= expect) && (ds_res.max_us <= expect + 2000U) &&
        (drift >= -allow) && (drift <= allow);
  ds_print_stats(st);
  chprintf(out, "  app wake-ups %lu aborts %lu%s%s\r\n",
           (unsigned long)ds_res.app_wakeups, (unsigned long)ds_res.app_aborts,
           ((st->sleeps == 0U) && (st->idles != 0U)) ? ", no sleeps FAIL" : "",
           (ds_res.deep && (st->deep_sleeps == 0U)) ? ", no deep sleeps FAIL" : "");
  ok &= (st->sleeps > 0U) || (st->idles == 0U);
  ok &= !ds_res.deep || (st->deep_sleeps > 0U);
  if (ds_res.deep) {
    chprintf(out, "  usb %s\r\n", ds_res.usb_back ? "back" : "FAIL");
    ok &= ds_res.usb_back;
  }
  return ok;
}

static uint32_t ds_seconds(const char *arg) {
  uint32_t n = 0U;

  while ((*arg >= '0') && (*arg <= '9')) {
    n = (n * 10U) + (uint32_t)(*arg++ - '0');
  }
  return ((n == 0U) || (n > 14U)) ? 10U : n;
}

/* Mean length of the sleeps without power saving, the reference.*/
static uint32_t ds_baseline(void) {

  ds_res.deep = false;
  ds_run(NULL, 3U);
  return (uint32_t)(ds_res.sum_us / 3U);
}

static bool cmd_ds_light(uint32_t seconds) {
  uint32_t base = ds_baseline();

  ds_res.deep = false;
  ds_run(&ds_light_cfg, seconds);
  ds_res.base_us = base;
  return ds_report();
}

static void cmd_ds_deep(uint32_t seconds) {
  systime_t start;
  uint32_t base;

  if (seconds > 7U) {
    seconds = 7U;           /* Checkpoints 1..7.*/
  }
  chprintf(out, "ds deep: USB off for %lu s, key S wakes the chip early; "
           "send dsr after\r\n", (unsigned long)seconds);

  /* Key S as the wake-up source: row high, column pulled down.*/
  links_idle();
  pad_out(DS_WAKE_ROW, 1U);
  (void)GIO_EnableDeepSleepWakeupSource((GIO_Index_t)DS_WAKE_COL, 1U,
                                        GIO_WAKEUP_MODE_HIGH_LEVEL,
                                        PINCTRL_PULL_DOWN);

  /* The platform's sleep timer needs the BLE controller: started once,
     with no profile (nothing advertises).*/
  chprintf(out, "ble controller %s\r\n", ing916BleStart() ? "started" : "already running or none");
  chThdSleepMilliseconds(200);

  base = ds_baseline();

  usbDisconnectBus(&USBD1);
  usbStop(&USBD1);

  ds_res.deep = true;
  ds_run(&ds_deep_cfg, seconds);
  ds_res.base_us = base;

  (void)GIO_EnableDeepSleepWakeupSource((GIO_Index_t)DS_WAKE_COL, 0U, 0U,
                                        PINCTRL_PULL_DOWN);
  links_idle();

  ds_res.usb_back = false;
  if (usbStart(&USBD1, &usbcfg) == HAL_RET_SUCCESS) {
    usbConnectBus(&USBD1);
    start = chVTGetSystemTime();
    while (chVTTimeElapsedSinceX(start) < TIME_MS2I(10000)) {
      if (USBD1.state == USB_ACTIVE) {
        ds_res.usb_back = true;
        break;
      }
      chThdSleepMilliseconds(50);
    }
  }
}

/*===========================================================================*/
/* Main.                                                                     */
/*===========================================================================*/

static void run(const char *line) {
  if (strcmp(line, "info") == 0) {
    cmd_info();
  }
  else if (strcmp(line, "gpt") == 0) {
    cmd_gpt();
  }
  else if (strcmp(line, "wdg") == 0) {
    cmd_wdg(false);
  }
  else if (strcmp(line, "wdg bite") == 0) {
    cmd_wdg(true);
  }
  else if (strcmp(line, "adc") == 0) {
    cmd_adc();
  }
  else if (strcmp(line, "pads") == 0) {
    cmd_pads();
  }
  else if (strcmp(line, "uart") == 0) {
    chprintf(out, "uart %s\r\n", cmd_uart() ? "ok" : "FAIL");
  }
  else if (strcmp(line, "spi") == 0) {
    chprintf(out, "spi %s\r\n", cmd_spi() ? "ok" : "FAIL");
  }
  else if (strcmp(line, "pwm") == 0) {
    chprintf(out, "pwm %s\r\n", cmd_pwm() ? "ok" : "FAIL");
  }
  else if (strcmp(line, "i2c") == 0) {
    chprintf(out, "i2c %s\r\n", cmd_i2c() ? "ok" : "FAIL");
  }
  else if (strcmp(line, "efl") == 0) {
    chprintf(out, "efl %s\r\n", cmd_efl() ? "ok" : "FAIL");
  }
  else if (strcmp(line, "keys") == 0) {
    bool ok = cmd_keys_wait();
    if (ok) {
      linked = true;
      ok &= cmd_uart();
      ok &= links_still_held();
      ok &= cmd_spi();
      ok &= links_still_held();
      ok &= cmd_pwm();
      ok &= links_still_held();
      linked = false;
    }
    links_idle();
    chprintf(out, "keys %s\r\n", ok ? "ok" : "FAIL");
  }
  else if (strncmp(line, "ds off", 6) == 0) {
    /* The same measurement without power saving: the reference.*/
    ds_reduce = true;
    ds_res.deep = false;
    ds_run(NULL, ds_seconds(line + 6 + (line[6] == ' ')));
    chprintf(out, "ds %s\r\n", ds_report() ? "ok" : "FAIL");
  }
  else if (strncmp(line, "ds lightr", 9) == 0) {
    ds_reduce = true;
    chprintf(out, "ds %s\r\n", cmd_ds_light(ds_seconds(line + 9 + (line[9] == ' '))) ?
             "ok" : "FAIL");
  }
  else if (strncmp(line, "ds light", 8) == 0) {
    ds_reduce = false;
    chprintf(out, "ds %s\r\n", cmd_ds_light(ds_seconds(line + 8 + (line[8] == ' '))) ?
             "ok" : "FAIL");
  }
  else if (strncmp(line, "ds deep", 7) == 0) {
    ds_reduce = false;
    cmd_ds_deep(ds_seconds(line + 7 + (line[7] == ' ')));
  }
  else if (strcmp(line, "ble") == 0) {
    chprintf(out, "ble controller %s\r\n", ing916BleStart() ? "started" : "already running or none");
  }
  else if (strcmp(line, "dst") == 0) {
    cmd_dst();
  }
  else if (strcmp(line, "dsf") == 0) {
    cmd_dsf();
  }
  else if (strcmp(line, "dsr") == 0) {
    chprintf(out, "ds %s\r\n", ds_report() ? "ok" : "FAIL");
  }
  else if (strcmp(line, "boot") == 0) {
    chprintf(out, "bootloader\r\n");
    chThdSleepMilliseconds(100);
    leave();
  }
  else if (line[0] != '\0') {
    chprintf(out, "commands: info gpt wdg \"wdg bite\" adc pads uart spi pwm i2c keys efl \"ds off N\" \"ds light N\" \"ds lightr N\" \"ds deep N\" dsr dsf dst ble boot\r\n");
  }
}

/* Activity, for the watcher.*/
static volatile systime_t last_activity;
static volatile systime_t command_started;
static volatile bool command_running;

static THD_WORKING_AREA(wa_console, 2048);
static THD_FUNCTION(console_thread, arg) {
  static char line[32];
  size_t len = 0U;

  (void)arg;
  chRegSetThreadName("console");
  while (true) {
    uint8_t ch;

    if (chnReadTimeout(&SDU1, &ch, 1U, TIME_MS2I(500)) != 1U) {
      continue;
    }
    last_activity = chVTGetSystemTime();
    if ((ch == '\r') || (ch == '\n')) {
      line[len] = '\0';
      command_started = chVTGetSystemTime();
      command_running = true;
      run(line);
      command_running = false;
      len = 0U;
      last_activity = chVTGetSystemTime();
    }
    else if (len < sizeof(line) - 1U) {
      line[len++] = (char)ch;
    }
  }
}

int main(void) {
  systime_t start;

  ds_trace_boot();
  halInit();
  chSysInit();

  sduObjectInit(&SDU1);
  sduStart(&SDU1, &serusbcfg);
  if (usbStart(serusbcfg.usbp, &usbcfg) != HAL_RET_SUCCESS) {
    chThdSleepMilliseconds(START_FAIL_DELAY_MS);
    ing916JumpToBootloader();
  }
  usbConnectBus(serusbcfg.usbp);

  start = chVTGetSystemTime();
  while (USBD1.state != USB_ACTIVE) {
    if (chVTTimeElapsedSinceX(start) > TIME_MS2I(CONFIGURE_TIMEOUT_MS)) {
      leave();
    }
    chThdSleepMilliseconds(100);
  }

  /* Commands below this thread, which keeps the timeouts.*/
  last_activity = chVTGetSystemTime();
  chThdCreateStatic(wa_console, sizeof(wa_console), NORMALPRIO - 1,
                    console_thread, NULL);
  while (true) {
    chThdSleepMilliseconds(500);
    if (command_running) {
      if (chVTTimeElapsedSinceX(command_started) >
          TIME_MS2I(COMMAND_TIMEOUT_MS)) {
        leave();
      }
    }
    else if (chVTTimeElapsedSinceX(last_activity) >
             TIME_MS2I(IDLE_TIMEOUT_MS)) {
      leave();
    }
  }
}
