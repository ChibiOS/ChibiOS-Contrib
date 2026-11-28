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

#include "hal.h"
#if defined(BOARD_IMX23_EVK)
#include "imx23_lvgl.h"
#include "mxs_pxp.h"
#endif

/* The bootlets may leave the DUART configured; do not wait indefinitely. */
static void trace_char(uint32_t c) {
  unsigned n = 1000000U;

  while (((IMX23_PL011->FR & IMX23_PL011_FR_TXFF) != 0U) && (n != 0U)) {
    n--;
  }
  if (n != 0U) {
    IMX23_PL011->DR = c;
    n = 1000000U;
    while (((IMX23_PL011->FR & IMX23_PL011_FR_BUSY) != 0U) && (n != 0U)) {
      n--;
    }
  }
}

static void trace_hex(uint32_t value) {
  static const char digits[] = "0123456789ABCDEF";
  unsigned shift = 32U;

  while (shift != 0U) {
    shift -= 4U;
    trace_char(digits[(value >> shift) & 0xFU]);
  }
}

void __real___early_init(void);
void __wrap___early_init(void) {
  trace_char('E');
  __real___early_init();
  trace_char('e');
}

int __real_main(void);
int __wrap_main(void) {
  trace_char('M');
  return __real_main();
}

void __real_halInit(void);
void __wrap_halInit(void) {
  trace_char('H');
  __real_halInit();
  trace_char('h');
}

void __real_imx23_dma_init(void);
void __wrap_imx23_dma_init(void) {
  trace_char('D');
  __real_imx23_dma_init();
  trace_char('d');
}

void __real_st_lld_init(void);
void __wrap_st_lld_init(void) {
  trace_char('T');
  __real_st_lld_init();
  trace_char('t');
}

void __real_chSysInit(void);
void __wrap_chSysInit(void) {
  trace_char('K');
  __real_chSysInit();
  trace_char('k');
}

msg_t __real_sioStart(SIODriver *siop, const SIOConfig *config);
msg_t __wrap_sioStart(SIODriver *siop, const SIOConfig *config) {
  msg_t result;

  trace_char('U');
  result = __real_sioStart(siop, config);
  trace_char('u');
  trace_char('\r');
  trace_char('\n');
  trace_char('C');
  trace_char('=');
  trace_hex(IMX23_REG(IMX23_CLKCTRL_CPU));
  trace_char(' ');
  trace_char('F');
  trace_char('=');
  trace_hex(IMX23_REG(IMX23_CLKCTRL_FRAC0));
  trace_char(' ');
  trace_char('S');
  trace_char('=');
  trace_hex(IMX23_REG(IMX23_CLKCTRL_CLKSEQ));
  trace_char('\r');
  trace_char('\n');
  return result;
}

#if defined(BOARD_IMX23_EVK)
void boot_trace_mark(uint32_t c) {
  trace_char(c);
}

void __real_imx23_lvgl_init(imx23_lvgl_t *lp, const mxs_lcdif_timing_t *timing,
                            void *fb, void *buf, uint32_t pixels, bool use_pxp);
void __wrap_imx23_lvgl_init(imx23_lvgl_t *lp, const mxs_lcdif_timing_t *timing,
                            void *fb, void *buf, uint32_t pixels, bool use_pxp) {
  trace_char('L');
  __real_imx23_lvgl_init(lp, timing, fb, buf, pixels, use_pxp);
  trace_char('l');
}

void __real_lv_init(void);
void __wrap_lv_init(void) {
  trace_char('V');
  __real_lv_init();
  trace_char('v');
}

void __real_mxs_pxp_init(void);
void __wrap_mxs_pxp_init(void) {
  trace_char('P');
  __real_mxs_pxp_init();
  trace_char('p');
}

void __real_mxs_lcdif_init(const mxs_lcdif_timing_t *timing, void *fb);
void __wrap_mxs_lcdif_init(const mxs_lcdif_timing_t *timing, void *fb) {
  trace_char('F');
  __real_mxs_lcdif_init(timing, fb);
  trace_char('f');
}

void __real_imx23_lvgl_start(imx23_lvgl_t *lp);
void __wrap_imx23_lvgl_start(imx23_lvgl_t *lp) {
  trace_char('B');
  __real_imx23_lvgl_start(lp);
  trace_char('b');
}

msg_t __real_mxs_pxp_run(const mxs_pxp_job_t *job, sysinterval_t timeout);
msg_t __wrap_mxs_pxp_run(const mxs_pxp_job_t *job, sysinterval_t timeout) {
  static bool traced;
  bool first = !traced;
  msg_t result;

  traced = true;
  if (first) {
    trace_char('X');
  }
  result = __real_mxs_pxp_run(job, timeout);
  if (first) {
    trace_char('x');
  }
  return result;
}
#endif
