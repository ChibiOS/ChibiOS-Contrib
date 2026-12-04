/*
    ChibiOS - Copyright (C) 2006-2026 Xael South.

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

#include <stdarg.h>
#include <stdlib.h>
#include <string.h>

#include "ch.h"
#include "hal.h"
#include "chprintf.h"
#include "shell.h"

#include "board.h"
#include "imx23_clock.h"
#include "mxs_audioout.h"
#include "tlsf_bindings.h"
#include "devmem.h"
#include "syslog.h"

#if !defined(IMX23_HELLO_SHELL_ONLY)
#define IMX23_HELLO_SHELL_ONLY 0
#endif

#if defined(BOARD_ENC28J60)
#include "hal_mac.h"
#include "encnet.h"
#include "ramfs.h"
#include "settings.h"
#endif

#if HAL_USE_USB
#include "usb_rndis.h"
#include "usb_net_lwip.h"
#include "lwip_start.h"
#include "telnetd.h"
#include "tftpd_lfs.h"
#include "net_shell.h"
#include "sio_sio.h"
#include "lwip/ip4_addr.h"
#include "lwip/netifapi.h"
#endif

#if defined(BOARD_IMX23_EVK)
#include "mxs_lcdif.h"
#include "mxs_pxp.h"
#include "imx23_lradc.h"
#include "imx23_lvgl.h"
#include "lvgl/lvgl.h"
#include "keypad.h"
#endif

/*
 * Console + shell on the PL011 DUART (pins configured in board.c).
 */
static const SIOConfig sio_console = {
  .baud     = 115200U,
  .framecfg = IMX23_SIO_LLD_8N1,
};

/* MHz with two decimals, e.g. 454.74 MHz. */
#define MHZ_ROUND(hz)   (((unsigned long)(hz) + 5000UL) / 10000UL)
#define MHZ_FMT         "%lu.%02lu MHz"
#define MHZ_ARGS(hz)    (MHZ_ROUND(hz) / 100UL), (MHZ_ROUND(hz) % 100UL)

/* Boot source selected by the BM pins (LCD_D0..D3, bank 1 pins 0..3),
   sampled before anything reconfigures them. */
static uint32_t boot_mode;

static const char *boot_source_name(uint32_t mode) {

  switch (mode) {
  case 0x0U: return "USB";
  case 0x1U: return "I2C";
  case 0x2U:
  case 0x3U:
  case 0x8U: return "SPI";
  case 0x4U: return "NAND";
  case 0x6U: return "JTAG";
  case 0x9U: return "SD/MMC (SSP1)";
  case 0xAU: return "SD/MMC (SSP2)";
  default:   return "unknown";
  }
}

/*
 * Timestamped application log.
 */
static void log_line(const char *fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  cli_syslog_vprintf(6U, fmt, ap);
  va_end(ap);
}

/*
 * "freq [0|1|2]" - switch CPU clock profile (480/240/120 MHz).
 */
static void cmd_freq(BaseSequentialStream *chp, int argc, char *argv[]) {

  if (argc == 0) {
    unsigned i;
    chprintf(chp, "current profile: %u, CPU = " MHZ_FMT "\r\n",
             imx23_clock_current_profile(),
             MHZ_ARGS(imx23_clock_cpu_hz()));
    for (i = 0U; i < IMX23_CLOCK_PROFILE_COUNT; i++) {
      chprintf(chp, "  %u: CPU=" MHZ_FMT " HBUS=" MHZ_FMT " VDDD=%u mV\r\n", i,
               MHZ_ARGS(IMX23_PLL0_HZ / imx23_clock_profiles[i].div_cpu),
               MHZ_ARGS(IMX23_PLL0_HZ / imx23_clock_profiles[i].div_hbus),
               (unsigned)imx23_clock_profiles[i].vddd_mV);
    }
    return;
  }

  unsigned p = (unsigned)atoi(argv[0]);
  uint32_t hz = imx23_clock_set_profile(p);
  log_line("freq -> profile %u, CPU = " MHZ_FMT, p, MHZ_ARGS(hz));
}

#if defined(BOARD_IMX23_EVK)
/*
 * LCD framebuffer (XRGB8888) and test pattern.
 */
static uint32_t lcd_fb[IMX23_LCD_WIDTH * IMX23_LCD_HEIGHT]
    __attribute__((aligned(32)));
static volatile uint32_t lcd_frames;

static void lcd_vsync_cb(void) {
  lcd_frames++;
}

static const mxs_lcdif_timing_t lcd_timing = {
  .width      = IMX23_LCD_WIDTH,
  .height     = IMX23_LCD_HEIGHT,
  .hsync_len  = IMX23_LCD_HSYNC,
  .hfp        = IMX23_LCD_HFP,
  .hbp        = IMX23_LCD_HBP,
  .vsync_len  = IMX23_LCD_VSYNC,
  .vfp        = IMX23_LCD_VFP,
  .vbp        = IMX23_LCD_VBP,
  .pixclk_hz  = IMX23_LCD_PIXCLK_HZ,
  .flags      = IMX23_LCD_FLAGS,
};

/*
 * LVGL port object + partial draw buffer (RGB565, one full-width band of
 * 40 lines). The flush callback blits through the PXP into lcd_fb.
 */
static imx23_lvgl_t lvgl1;
static uint16_t lvgl_draw_buf[IMX23_LCD_WIDTH * 40U];


static void btn_event_cb(lv_event_t *e) {
  static unsigned count;
  lv_obj_t *label = (lv_obj_t *)lv_event_get_user_data(e);

  count++;
  lv_label_set_text_fmt(label, "clicked %u times", count);
}

static void lvgl_ui_init(void) {
  lv_obj_t *scr = lv_screen_active();
  lv_obj_t *label, *btn, *btn_label, *slider;

  lv_obj_set_style_bg_color(scr, lv_color_hex(0x003a57), 0);

  label = lv_label_create(scr);
  lv_label_set_text_fmt(label, "ChibiOS/RT on i.MX23 EVK\nLVGL %d.%d.%d",
                        LVGL_VERSION_MAJOR, LVGL_VERSION_MINOR,
                        LVGL_VERSION_PATCH);
  lv_obj_align(label, LV_ALIGN_TOP_MID, 0, 10);
  lv_obj_set_style_text_color(label, lv_color_hex(0xFFFFFF), 0);

  btn = lv_button_create(scr);
  lv_obj_set_size(btn, 160, 50);
  lv_obj_align(btn, LV_ALIGN_CENTER, 0, -10);
  btn_label = lv_label_create(btn);
  lv_label_set_text(btn_label, "click me");
  lv_obj_center(btn_label);

  {
    lv_obj_t *cnt = lv_label_create(scr);
    lv_obj_align(cnt, LV_ALIGN_CENTER, 0, 40);
    lv_obj_set_style_text_color(cnt, lv_color_hex(0xFFD700), 0);
    lv_label_set_text(cnt, "clicked 0 times");
    lv_obj_add_event_cb(btn, btn_event_cb, LV_EVENT_CLICKED, cnt);
  }

  slider = lv_slider_create(scr);
  lv_obj_set_width(slider, 200);
  lv_obj_align(slider, LV_ALIGN_BOTTOM_MID, 0, -20);
  lv_slider_set_value(slider, 60, LV_ANIM_OFF);
}

/*
 * LCD backlight on PWM channel 2 (pad GPIO_1_28, function 0).
 * "backlight [0-100]" - duty cycle in percent.
 */
#define BOARD_BACKLIGHT_PWM_CHANNEL   2U
#define BOARD_BACKLIGHT_PWM_FREQ_HZ   1000000U   /* timer clock */
#define BOARD_BACKLIGHT_PWM_PERIOD    100U      /* -> 10 kHz PWM   */

static const PWMConfig pwm_backlight_cfg = {
  .frequency = BOARD_BACKLIGHT_PWM_FREQ_HZ,
  .period    = BOARD_BACKLIGHT_PWM_PERIOD,
  .callback  = NULL,
  .channels  = {
    [0 ... IMX23_PWM_CHANNELS - 1] = { PWM_OUTPUT_DISABLED, NULL },
    [BOARD_BACKLIGHT_PWM_CHANNEL]  = { PWM_OUTPUT_ACTIVE_HIGH, NULL },
  },
};

static void lcd_power_on(void) {
  palSetPad(BOARD_LCD_POWER_PORT, BOARD_LCD_POWER_PAD);
  palSetPadMode(BOARD_LCD_POWER_PORT, BOARD_LCD_POWER_PAD,
                PAL_MODE_OUTPUT_PUSHPULL);
  chThdSleepMilliseconds(100);
}

#if IMX23_HELLO_SHELL_ONLY
static bool lcd_test_started;
static bool lvgl_test_started;

static void cmd_fbtest(BaseSequentialStream *chp, int argc, char *argv[]) {
  static const uint32_t colors[] = {
    0x00FFFFFFU, 0x00FFFF00U, 0x0000FFFFU, 0x0000FF00U,
    0x00FF00FFU, 0x00FF0000U, 0x000000FFU, 0x00000000U
  };
  uint32_t x, y;

  (void)argc;
  (void)argv;

  if (lvgl_test_started) {
    chprintf(chp, "LVGL is running; reset before fbtest\r\n");
    return;
  }

  for (y = 0U; y < IMX23_LCD_HEIGHT; y++) {
    for (x = 0U; x < IMX23_LCD_WIDTH; x++) {
      lcd_fb[y * IMX23_LCD_WIDTH + x] =
          colors[x * (sizeof(colors) / sizeof(colors[0])) / IMX23_LCD_WIDTH];
    }
  }

  if (!lcd_test_started) {
    lcd_power_on();
    mxs_lcdif_init(&lcd_timing, lcd_fb);
    palSetPad(BOARD_BACKLIGHT_PORT, BOARD_BACKLIGHT_PAD);
    palSetPadMode(BOARD_BACKLIGHT_PORT, BOARD_BACKLIGHT_PAD,
                  PAL_MODE_OUTPUT_PUSHPULL);
    lcd_test_started = true;
  }
  chprintf(chp, "LCD color bars enabled\r\n");
}

static void cmd_lvgltest(BaseSequentialStream *chp, int argc, char *argv[]) {
  static const imx23_lradc_ts_t ts = {
    .x_sense = BOARD_TOUCH_X_SENSE,
    .y_sense = BOARD_TOUCH_Y_SENSE,
    .raw_min = BOARD_TOUCH_RAW_MIN,
    .raw_max = BOARD_TOUCH_RAW_MAX,
    .invert_y = BOARD_TOUCH_INVERT_Y,
  };
  bool touch = (argc == 1) && (strcmp(argv[0], "touch") == 0);

  if ((argc != 0) && !touch) {
    chprintf(chp, "usage: lvgltest [touch]\r\n");
    return;
  }

  if (lvgl_test_started) {
    chprintf(chp, "LVGL is already running\r\n");
    return;
  }

  lcd_power_on();
  imx23_lvgl_init(&lvgl1, &lcd_timing, lcd_fb, lvgl_draw_buf,
                  IMX23_LCD_WIDTH * 40U, false);
  palSetPad(BOARD_BACKLIGHT_PORT, BOARD_BACKLIGHT_PAD);
  palSetPadMode(BOARD_BACKLIGHT_PORT, BOARD_BACKLIGHT_PAD,
                PAL_MODE_OUTPUT_PUSHPULL);
  lvgl_ui_init();
  if (touch) {
    imx23_lvgl_add_touch(&lvgl1, &ts);
  }
  lvgl_test_started = true;
  imx23_lvgl_start(&lvgl1);
  chprintf(chp, "LVGL started with CPU rendering%s\r\n",
           touch ? " and uncalibrated touch" : "");
}

static void cmd_touchstat(BaseSequentialStream *chp, int argc, char *argv[]) {
  (void)argc;
  (void)argv;
  if (!lvgl_test_started || lvgl1.indev == NULL) {
    chprintf(chp, "start lvgltest touch first\r\n");
    return;
  }
  chprintf(chp, "touch samples: pressed=%lu released=%lu transitions=%lu errors=%lu\r\n",
           (unsigned long)lvgl1.touch_pressed, (unsigned long)lvgl1.touch_released,
           (unsigned long)lvgl1.touch_transitions, (unsigned long)lvgl1.touch_errors);
  chprintf(chp, "ticks: touch=%lu flush=%lu handler=%lu max_handler=%lu flushes=%lu frames=%lu\r\n",
           (unsigned long)lvgl1.touch_ticks, (unsigned long)lvgl1.flush_ticks,
           (unsigned long)lvgl1.handler_ticks, (unsigned long)lvgl1.handler_max_ticks,
           (unsigned long)lvgl1.flushes, (unsigned long)lvgl1.rendered_frames);
}
#endif

static void cmd_backlight(BaseSequentialStream *chp, int argc, char *argv[]) {
  unsigned pct;

  if (argc == 0) {
    chprintf(chp, "usage: backlight <0-100>\r\n");
    return;
  }
  pct = (unsigned)atoi(argv[0]);
  if (pct > 100U) {
    pct = 100U;
  }
  pwmEnableChannel(&PWMD1, BOARD_BACKLIGHT_PWM_CHANNEL,
                   (pwmcnt_t)((BOARD_BACKLIGHT_PWM_PERIOD * pct) / 100U));
  log_line("backlight -> %u%%", pct);
}
#endif /* BOARD_IMX23_EVK */

#if defined(BOARD_IMX23_EVK)
/*
 * "pxp" - blit the top half of the framebuffer onto the bottom half
 * through the PXP (exercises the mem2mem path used for LVGL flushes).
 */
static void cmd_pxp(BaseSequentialStream *chp, int argc, char *argv[]) {
  mxs_pxp_job_t job;
  msg_t msg;

  (void)argc; (void)argv;

  memset(&job, 0, sizeof(job));
  job.src     = &lcd_fb[0];
  job.src_w   = IMX23_LCD_WIDTH;
  job.src_h   = IMX23_LCD_HEIGHT / 2U;
  job.src_fmt = MXS_PXP_S0_FMT_RGB888;
  job.dst     = &lcd_fb[(IMX23_LCD_HEIGHT / 2U) * IMX23_LCD_WIDTH];
  job.dst_w   = IMX23_LCD_WIDTH;
  job.dst_h   = IMX23_LCD_HEIGHT / 2U;
  job.dst_fmt = MXS_PXP_OUT_FMT_RGB888;

  msg = mxs_pxp_run(&job, TIME_MS2I(1000));
  chprintf(chp, "pxp blit: %s\r\n", (msg == MSG_OK) ? "OK" : "FAILED");
  log_line("pxp blit %s", (msg == MSG_OK) ? "OK" : "FAILED");
}
#endif

#if defined(BOARD_IMX23_EVK)
/* "adc <pad 0-7>" - single LRADC conversion; "adc touch" - raw touch x/y. */
static void cmd_adc(BaseSequentialStream *chp, int argc, char *argv[]) {

  imx23_lradc_init();
  if (argc >= 1U && strcmp(argv[0], "touch") == 0) {
    static const imx23_lradc_ts_t ts = {
      .x_sense = BOARD_TOUCH_X_SENSE,
      .y_sense = BOARD_TOUCH_Y_SENSE,
      .raw_min = BOARD_TOUCH_RAW_MIN,
      .raw_max = BOARD_TOUCH_RAW_MAX,
      .invert_y = BOARD_TOUCH_INVERT_Y,
    };
    uint16_t xr, yr;
    int rc = imx23_lradc_touch_read(&ts, &xr, &yr);
    if (rc == MSG_OK) {
      chprintf(chp, "touch: pressed x_raw=%u y_raw=%u\r\n",
               (unsigned)xr, (unsigned)yr);
    }
    else if (rc == IMX23_LRADC_TOUCH_RELEASED) {
      chprintf(chp, "touch: released\r\n");
    }
    else {
      chprintf(chp, "touch: conversion failed (%d)\r\n", rc);
    }
    return;
  }
  if (argc >= 1U) {
    unsigned pad = (unsigned)strtoul(argv[0], NULL, 0);
    uint32_t value;
    msg_t result;
    if (pad > 7U) {
      chprintf(chp, "pad 0..7\r\n");
      return;
    }
    result = imx23_lradc_read((uint8_t)pad, TIME_MS2I(100), &value);
    if (result != MSG_OK) {
      chprintf(chp, "lradc pad %u: conversion failed (%d)\r\n", pad, result);
      return;
    }
    chprintf(chp, "lradc pad %u: %lu (0x%lx)\r\n", pad,
             (unsigned long)value, (unsigned long)value);
    return;
  }
  chprintf(chp, "usage: adc <pad 0-7> | adc touch\r\n");
}

/* "keypad" - scan the matrix keypad (rows GPIO, cols via LRADC). */
static uint32_t keypad_adc_cb(void *ctx, uint8_t ch, sysinterval_t to) {
  bool *failed = (bool *)ctx;
  uint32_t value;

  if (imx23_lradc_read(ch, to, &value) != MSG_OK) {
    *failed = true;
    return UINT32_MAX;
  }
  return value;
}

static void cmd_keypad(BaseSequentialStream *chp, int argc, char *argv[]) {
  static const ioline_t rows[4] = BOARD_KEYPAD_ROWS;
  static const uint8_t cols[4] = BOARD_KEYPAD_COLS;
  static Keypad kp;
  bool failed = false;
  char k;

  (void)argc; (void)argv;
  imx23_lradc_init();
  keypadInit(&kp, keypad_adc_cb, &failed, rows, 4U, cols, 4U,
             BOARD_KEYPAD_MAP, BOARD_KEYPAD_THRESHOLD);
  k = keypadScan(&kp);
  if (failed) {
    chprintf(chp, "keypad: ADC conversion failed\r\n");
    return;
  }
  chprintf(chp, "keypad: %c\r\n", k != 0 ? k : '-');
}
#endif /* BOARD_IMX23_EVK */

/*
 * "tone [hz] [ms]" - play a sine wave on the mxs-builtin DAC (44100 Hz,
 * 16-bit stereo) through the APBX DMA channel.
 */
#define TONE_RATE_HZ    44100U
#define TONE_BUF_FRAMES 2048U

static int16_t tone_buf[TONE_BUF_FRAMES * 2U];

/* 256-entry sine table, amplitude 127. */
static const int8_t sine_tab[256] = {
   0,  3,  6,  9, 12, 16, 19, 22, 25, 28, 31, 34, 37, 40, 43, 46,
  49, 52, 54, 57, 60, 63, 65, 68, 71, 73, 76, 78, 81, 83, 85, 88,
  90, 92, 94, 96, 98,100,102,104,106,108,109,111,113,114,116,117,
 119,120,121,122,124,125,126,127,127,127,126,125,124,122,121,120,
 119,117,116,114,113,111,109,108,106,104,102,100, 98, 96, 94, 92,
  90, 88, 85, 83, 81, 78, 76, 73, 71, 68, 65, 63, 60, 57, 54, 52,
  49, 46, 43, 40, 37, 34, 31, 28, 25, 22, 19, 16, 12,  9,  6,  3,
   0, -3, -6, -9,-12,-16,-19,-22,-25,-28,-31,-34,-37,-40,-43,-46,
 -49,-52,-54,-57,-60,-63,-65,-68,-71,-73,-76,-78,-81,-83,-85,-88,
 -90,-92,-94,-96,-98,-100,-102,-104,-106,-108,-109,-111,-113,-114,
 -116,-117,-119,-120,-121,-122,-124,-125,-126,-127,-127,-127,-126,
 -125,-124,-122,-121,-120,-119,-117,-116,-114,-113,-111,-109,-108,
 -106,-104,-102,-100,-98,-96,-94,-92,-90,-88,-85,-83,-81,-78,-76,
 -73,-71,-68,-65,-63,-60,-57,-54,-52,-49,-46,-43,-40,-37,-34,-31,
 -28,-25,-22,-19,-16,-12, -9, -6, -3,  0,  3,  6,  9, 12, 16, 19
};
/* note: entries 128..255 mirror 127..0 with sign flip via (256 - i) trick
   handled below; simpler: use index (phase & 255) and negate when in
   second half of the table range. */

static void cmd_tone(BaseSequentialStream *chp, int argc, char *argv[]) {
  static const mxs_audio_config_t audio_cfg = {
    .rate = TONE_RATE_HZ, .bits = 16U, .volume = 60U,
  };
  unsigned hz = (argc > 0) ? (unsigned)atoi(argv[0]) : 440U;
  unsigned ms = (argc > 1) ? (unsigned)atoi(argv[1]) : 500U;
  unsigned total = (TONE_RATE_HZ * ms) / 1000U;
  unsigned done = 0U;
  msg_t msg = MSG_OK;

  if (hz == 0U) hz = 440U;

  mxs_audio_init(&audio_cfg);

  while (done < total && msg == MSG_OK) {
    unsigned n = total - done;
    unsigned i;
    if (n > TONE_BUF_FRAMES) n = TONE_BUF_FRAMES;
    for (i = 0U; i < n; i++) {
      /* 256 steps per period */
      unsigned phase = ((i + done) * hz * 256U) / TONE_RATE_HZ;
      unsigned idx = phase & 0xFFU;
      int v = sine_tab[idx];
      int16_t smp = (int16_t)(v * 100);
      tone_buf[2U * i]      = smp;
      tone_buf[2U * i + 1U] = smp;
    }
    msg = mxs_audio_play(tone_buf, n * 4U, TIME_MS2I(2000));
    done += n;
  }

  mxs_audio_stop();
  chprintf(chp, "tone %u Hz %u ms: %s\r\n", hz, ms,
           (msg == MSG_OK) ? "done" : "FAILED");
  log_line("tone %u Hz %u ms %s", hz, ms, (msg == MSG_OK) ? "done" : "FAILED");
}

#if defined(BOARD_ENC28J60)

/*
 * ENC28J60 on SSP0 (SPID1), CS = GPIO pad from board.h.
 */
static const SPIConfig enc_spi_cfg = {
  .ssport = GPIOB,                 /* BOARD_ENC28J60_CS_BANK -> GPIOB (bank1) */
  .sspad  = BOARD_ENC28J60_CS_PIN,
  .clock  = BOARD_ENC28J60_SPI_CLK_HZ,
  .mode   = 0U,                    /* SPI mode 0 */
};

static const ETHSPIConfig eth_spi_cfg = {
  .driver             = &SPID1,    /* SSP0 */
  .config             = &enc_spi_cfg,
  .reset_trc_delay_ms = 1U,
  .reset_tpl_delay_ms = 10U,
  .reset_line         = PAL_LINE(GPIOB, BOARD_ENC28J60_RESET_PIN),
#if ETH_USE_CALLBACKS == TRUE
  .irq_line           = PAL_LINE(GPIOC, BOARD_ENC28J60_IRQ_PIN),
#endif
};

static const ETHPhyConfig eth_phy_cfg = {
  .conf_by = ETH_PHY_CONF_BY_SW,
  .mode    = ETH_PHY_MODE_AUTO,
  .speed   = ETH_PHY_SPEED_100,
  .duplex  = ETH_PHY_DUPLEX_FULL,
};

MACDriver ETHD1 = {
  .spi_config = &eth_spi_cfg,
  .phy_config = &eth_phy_cfg,
};

static const uint8_t mac_addr[6] = { 0x02U, 0x00U, 0x00U, 0x00U, 0x00U, 0x01U };

static const MACConfig mac_cfg = {
  .mac_address = mac_addr,
};

static void cmd_mac(BaseSequentialStream *chp, int argc, char *argv[]) {
  (void)argc; (void)argv;
  chprintf(chp, "ENC28J60 link: %s\r\n",
           mac_lld_poll_link_status(&ETHD1) ? "UP" : "DOWN");
}
#endif /* BOARD_ENC28J60 */

#include "mxs_dcp.h"

#if defined(BOARD_IMX23_EVK)
#include "imx23_gpmi_nand.h"
#include "nand_lfs.h"
#include "imx23_romboot.h"
#if defined(NAND_REMAP_TEST)
#include "nand_remap_test.h"
#endif

static bool nand_ready;
static nand_lfs_t nand_lfs;
static imx23_romboot_t romboot;

/* LittleFS volume starts past the ROM boot area (NCB/LDLB/DBBT + SB). */
static uint32_t lfs_base_lblock(void) {

  return imx23_romboot_lfs_base(&IMX23NAND1, IMX23_ROMBOOT_RESERVE_BLOCKS);
}

/* nand_lfs_bd_t operations wrapping the GPMI NAND logical block device. */
static uint32_t nand_bd_lblocks(void *ctx) {

  return imx23_nand_lblocks((IMX23NANDDriver *)ctx);
}

static int nand_bd_lread(void *ctx, uint32_t lblock, uint32_t off,
                         uint8_t *buf, uint32_t len) {

  return imx23_nand_lread((IMX23NANDDriver *)ctx, lblock, off, buf, len);
}

static int nand_bd_lwrite_page(void *ctx, uint32_t lblock, uint32_t page,
                               const uint8_t *data, uint32_t len) {

  return imx23_nand_lwrite_page((IMX23NANDDriver *)ctx, lblock, page, data,
                                len);
}

static int nand_bd_lerase(void *ctx, uint32_t lblock) {

  return imx23_nand_lerase((IMX23NANDDriver *)ctx, lblock);
}

/* page_size/block_size are filled in by nand_ensure() once the chip is
   probed. */
static nand_lfs_bd_t nand_bd = {
  .ctx         = &IMX23NAND1,
  .page_size   = 0U,
  .block_size  = 0U,
  .lblocks     = nand_bd_lblocks,
  .lread       = nand_bd_lread,
  .lwrite_page = nand_bd_lwrite_page,
  .lerase      = nand_bd_lerase,
};

/* Lazily initialize the GPMI NAND (the BBT scan takes a moment). */
static int nand_ensure(void) {

  if (!nand_ready) {
    const imx23_nand_geo_t *g;
    int rc = imx23_nand_init(&IMX23NAND1, 0U);
    if (rc != IMX23_NAND_OK) {
      return rc;
    }
    g = imx23_nand_geo(&IMX23NAND1);
    nand_bd.page_size  = g->page_size;
    nand_bd.block_size = g->block_size;
    nand_ready = true;
  }
  return IMX23_NAND_OK;
}

static void hexdump(BaseSequentialStream *chp, const uint8_t *p, uint32_t len) {
  uint32_t i;

  for (i = 0U; i < len; i += 16U) {
    uint32_t j;
    chprintf(chp, "%08lx: ", (unsigned long)(i));
    for (j = 0U; j < 16U; j++) {
      if (i + j < len) {
        chprintf(chp, "%02x ", p[i + j]);
      }
      else {
        chprintf(chp, "   ");
      }
    }
    chprintf(chp, "\r\n");
  }
}

/* U-Boot-style: nand info | nand erase <block> |
   nand read <addr> <block> <page> [len] [raw] |
   nand write <addr> <block> <page> [len] [raw]                        */
static void cmd_nand(BaseSequentialStream *chp, int argc, char *argv[]) {
  const imx23_nand_geo_t *g;
  int rc;

  rc = nand_ensure();
  if (rc != IMX23_NAND_OK) {
    chprintf(chp, "nand init failed: %d\r\n", rc);
    return;
  }
  g = imx23_nand_geo(&IMX23NAND1);

  if (argc < 1U) {
    chprintf(chp, "usage: nand info|erase <blk>|eraseall|scrub yes|scrub full yes|scrub <blk> [full]|markbad <blk>|read <addr> <blk> <page> [len] [raw]|write <addr> <blk> <page> [len] [raw]|bootwrite <ramfs .sb file> [slot 0|1]|bootslot <0|1> <sectors>\r\n");
    return;
  }

  /* Re-point the LDLB at an existing boot slot (roll back / switch). */
  if (strcmp(argv[0], "bootslot") == 0 && argc >= 3U) {
    uint32_t slot = (uint32_t)strtoul(argv[1], NULL, 0);
    uint32_t sect = (uint32_t)strtoul(argv[2], NULL, 0);
    int rc2;

    imx23_romboot_init(&romboot, &IMX23NAND1);
    rc2 = imx23_romboot_set_boot_slot(&romboot, slot, sect);
    chprintf(chp, "bootslot %lu (%lu sectors): %s (%d)\r\n",
             (unsigned long)slot, (unsigned long)sect,
             rc2 == IMX23_NAND_OK ? "OK" : "FAILED", rc2);
    return;
  }

  /* Write an SB bootstream staged in the RAM filesystem (via tftp) into
     the ROM boot area: NCB/LDLB/DBBT in the first six search areas, image
     in slot 0 or 1 behind them. The .sb is produced on the host by
     elftosb. */
  if (strcmp(argv[0], "bootwrite") == 0 && argc >= 2U) {
    uint32_t sz, slot = (argc >= 3U) ? (uint32_t)strtoul(argv[2], NULL, 0) : 0U;
    int rc2;

    if (!ramfs_file_open(chp, argv[1], &sz)) {
      return;
    }
    if (sz == 0U) {
      chprintf(chp, "bootwrite: %s is empty\r\n", argv[1]);
      ramfs_file_close();
      return;
    }
    imx23_romboot_init(&romboot, &IMX23NAND1);
    chprintf(chp, "bootwrite: writing %lu bytes of %s to slot %lu (image from block %lu)...\r\n",
             (unsigned long)sz, argv[1], (unsigned long)slot,
             (unsigned long)imx23_romboot_bootstream_block(g, slot));
    rc2 = imx23_romboot_write_sb(&romboot, ramfs_file_read, NULL, sz, slot);
    if (rc2 == IMX23_NAND_OK) {
      uint32_t bad_blk = 0U;

      chprintf(chp, "bootwrite: written, verifying...\r\n");
      rc2 = imx23_romboot_verify_sb(&romboot, ramfs_file_read, NULL, sz, slot,
                                    &bad_blk);
      if (rc2 != IMX23_NAND_OK) {
        chprintf(chp, "bootwrite: verify failed in block %lu\r\n",
                 (unsigned long)bad_blk);
      }
    }
    ramfs_file_close();
    chprintf(chp, "bootwrite: %s (%d)\r\n",
             rc2 == IMX23_NAND_OK ? "OK, verified - reset to boot from NAND" :
                                    "FAILED",
             rc2);
    return;
  }

  if (strcmp(argv[0], "info") == 0) {
    uint32_t b, bad = 0U;
    chprintf(chp, "NAND: %s\r\n", g->name);
    chprintf(chp, "JEDEC ID: %02x %02x %02x %02x %02x\r\n",
             g->id[0], g->id[1], g->id[2], g->id[3], g->id[4]);
    chprintf(chp, "page %lu + oob %lu, block %lu (%lu pages), %lu blocks (%lu pages)\r\n",
             (unsigned long)g->page_size, (unsigned long)g->oob_size,
             (unsigned long)g->block_size, (unsigned long)g->pages_per_block,
             (unsigned long)g->blocks, (unsigned long)g->pages);
    chprintf(chp, "BCH: ecc %u bits/512B, %u chunks, layout0=0x%08lx layout1=0x%08lx\r\n",
             g->ecc_strength, g->ecc_chunks,
             (unsigned long)IMX23NAND1.layout0, (unsigned long)IMX23NAND1.layout1);
    for (b = 0U; b < g->blocks; b++) {
      if (imx23_nand_is_bad(&IMX23NAND1, b)) {
        bad++;
      }
    }
    chprintf(chp, "BBT: %lu bad of %lu blocks, %lu good (logical) blocks\r\n",
             (unsigned long)bad, (unsigned long)g->blocks,
             (unsigned long)g->good_blocks);
    for (b = 0U; b < g->blocks; b++) {
      if (imx23_nand_is_bad(&IMX23NAND1, b)) {
        chprintf(chp, "  bad block %lu\r\n", (unsigned long)b);
      }
    }
    return;
  }

  /* Erase every block except the ones currently known bad, so the factory
     bad block marks survive. */
  if (strcmp(argv[0], "eraseall") == 0) {
    uint32_t b, done = 0U, failed = 0U, skipped = 0U;

    for (b = 0U; b < g->blocks; b++) {
      if (imx23_nand_is_bad(&IMX23NAND1, b)) {
        skipped++;
        continue;
      }
      rc = imx23_nand_erase_block(&IMX23NAND1, b);
      if (rc == IMX23_NAND_OK) {
        done++;
      }
      else if (rc == IMX23_NAND_ERR_ERASE) {
        rc = imx23_nand_mark_bad(&IMX23NAND1, b);
        failed++;
        if (rc != IMX23_NAND_OK) {
          chprintf(chp, "block %lu: bad mark not verified (%d); stopping\r\n",
                   (unsigned long)b, rc);
          return;
        }
        chprintf(chp, "erase block %lu failed, marked bad\r\n", (unsigned long)b);
      }
      else {
        chprintf(chp, "erase block %lu: error %d; stopping\r\n",
                 (unsigned long)b, rc);
        return;
      }
      if ((b & 0x3FFU) == 0x3FFU) {
        chprintf(chp, "  %lu blocks\r\n", (unsigned long)(b + 1U));
      }
    }
    chprintf(chp, "eraseall: %lu erased, %lu skipped (bad), %lu failed\r\n",
             (unsigned long)done, (unsigned long)skipped,
             (unsigned long)failed);
    return;
  }

  /* Scrubbing destroys bad-block marks, including factory marks. */
  if (strcmp(argv[0], "scrub") == 0) {
    uint32_t b, was_bad = 0U, now_bad = 0U, cleared = 0U, newly = 0U;
    static uint8_t wasb[IMX23_NAND_MAX_BLOCKS];
    bool full = false;

    if (argc >= 2 && strcmp(argv[1], "yes") != 0 &&
        strcmp(argv[1], "full") != 0) {
      char *end;
      unsigned long block = strtoul(argv[1], &end, 0);

      if (argv[1][0] == '\0' || argv[1][0] == '-' || *end != '\0' ||
          block >= g->blocks || argc > 3 ||
          (argc == 3 && strcmp(argv[2], "full") != 0)) {
        chprintf(chp, "invalid scrub block or mode\r\n");
        return;
      }
      b = (uint32_t)block;
      full = argc == 3;
      rc = imx23_nand_scrub_block(&IMX23NAND1, b, full);
      chprintf(chp, "scrub block %lu: %s (rc %d); rescan required\r\n",
               (unsigned long)b, rc == IMX23_NAND_OK ? "erase/check passed" :
               rc == IMX23_NAND_ERR_ERASE ? "bad, mark verified" :
               "error, mark may not persist", rc);
      return;
    }
    if (argc == 3 && strcmp(argv[1], "full") == 0 &&
        strcmp(argv[2], "yes") == 0) {
      full = true;
    }
    else if (argc != 2 || strcmp(argv[1], "yes") != 0) {
      chprintf(chp, "scrub destroys ALL data and factory marks: nand scrub yes | nand scrub full yes | nand scrub <blk> [full]\r\n");
      return;
    }
    chprintf(chp, "scrub: start; factory marks will be erased\r\n");
    for (b = 0U; b < g->blocks; b++) {
      wasb[b] = imx23_nand_is_bad(&IMX23NAND1, b) ? 1U : 0U;
      was_bad += wasb[b];
    }
    for (b = 0U; b < g->blocks; b++) {
      rc = imx23_nand_scrub_block(&IMX23NAND1, b, full);
      if (rc == IMX23_NAND_ERR_ERASE) {
        chprintf(chp, "block %lu bad, marked\r\n", (unsigned long)b);
        now_bad++;
        if (!wasb[b]) {
          newly++;
        }
      }
      else if (rc != IMX23_NAND_OK) {
        chprintf(chp, "scrub block %lu: error %d; stopped, bad mark may not persist\r\n",
                 (unsigned long)b, rc);
        return;
      }
      else if (wasb[b]) {
        cleared++;
      }
      if ((b & 0x1FFU) == 0x1FFU) {
        chprintf(chp, "  %lu blocks, t=%lu ms\r\n", (unsigned long)(b + 1U),
                 (unsigned long)TIME_I2MS(chVTGetSystemTime()));
      }
      chThdSleepMilliseconds(1);
    }
    rc = imx23_nand_scan(&IMX23NAND1);
    chprintf(chp, "scrub: was bad %lu, bad now %lu (%lu newly bad, %lu cleared), rescan %s\r\n",
             (unsigned long)was_bad, (unsigned long)now_bad,
             (unsigned long)newly, (unsigned long)cleared,
             rc == IMX23_NAND_OK ? "OK" : "FAILED");
    return;
  }

  if (strcmp(argv[0], "markbad") == 0 && argc >= 2U) {
    char *end;
    unsigned long blk = strtoul(argv[1], &end, 0);

    if (argc != 2 || argv[1][0] == '\0' || argv[1][0] == '-' ||
        *end != '\0' || blk >= g->blocks) {
      chprintf(chp, "invalid block\r\n");
      return;
    }
    rc = imx23_nand_mark_bad(&IMX23NAND1, (uint32_t)blk);
    chprintf(chp, "block %lu: %s (%d)\r\n", blk,
             rc == IMX23_NAND_OK ? "bad mark verified" :
             "bad in RAM, flash mark not verified", rc);
    return;
  }

  if (strcmp(argv[0], "erase") == 0 && argc >= 2U) {
    uint32_t blk = (uint32_t)strtoul(argv[1], NULL, 0);
    rc = imx23_nand_erase_block(&IMX23NAND1, blk);
    chprintf(chp, "erase block %lu: %s\r\n", (unsigned long)blk,
             rc == IMX23_NAND_OK ? "OK" : "FAILED");
    if (rc == IMX23_NAND_ERR_ERASE) {
      rc = imx23_nand_mark_bad(&IMX23NAND1, blk);
      chprintf(chp, "block %lu: %s (%d)\r\n", (unsigned long)blk,
               rc == IMX23_NAND_OK ? "bad mark verified" :
               "bad in RAM, flash mark not verified", rc);
    }
    return;
  }

  if ((strcmp(argv[0], "read") == 0 || strcmp(argv[0], "write") == 0) &&
      argc >= 4U) {
    int writing = (strcmp(argv[0], "write") == 0);
    uint8_t *addr = (uint8_t *)(uintptr_t)strtoul(argv[1], NULL, 0);
    uint32_t blk   = (uint32_t)strtoul(argv[2], NULL, 0);
    uint32_t page  = (uint32_t)strtoul(argv[3], NULL, 0);
    uint32_t len   = (argc >= 5U) ? (uint32_t)strtoul(argv[4], NULL, 0)
                                  : g->page_size;
    int raw = 0;
    uint32_t i, done = 0U;
    uint8_t tmp[IMX23_NAND_MAX_PAGE_SIZE];

    if (argc >= 6U && strcmp(argv[5], "raw") == 0) {
      raw = 1;
    }
    if (blk >= g->blocks || page >= g->pages_per_block ||
        len == 0U || len > 64U * 1024U) {
      chprintf(chp, "bad args\r\n");
      return;
    }
    while (done < len) {
      uint32_t pp = blk * g->pages_per_block + page + (done / g->page_size);
      uint32_t chunk = g->page_size;
      if (chunk > len - done) {
        chunk = len - done;
      }
      if (writing) {
        memcpy(tmp, addr + done, chunk);
        rc = raw ? imx23_nand_write_page_raw(&IMX23NAND1, pp, tmp, NULL)
                 : imx23_nand_write_page(&IMX23NAND1, pp, tmp, NULL);
      }
      else {
        rc = raw ? imx23_nand_read_page_raw(&IMX23NAND1, pp, tmp, NULL)
                 : imx23_nand_read_page(&IMX23NAND1, pp, tmp, NULL, NULL);
        if (rc == IMX23_NAND_OK) {
          memcpy(addr + done, tmp, chunk);
        }
      }
      if (rc != IMX23_NAND_OK) {
        chprintf(chp, "%s page %lu failed: %d\r\n",
                 writing ? "write" : "read", (unsigned long)pp, rc);
        return;
      }
      done += chunk;
    }
    chprintf(chp, "%s %lu bytes %s block %lu page %lu%s: OK\r\n",
             writing ? "wrote" : "read", (unsigned long)len,
             writing ? "to" : "from", (unsigned long)blk, (unsigned long)page,
             raw ? " (raw)" : "");
    if (!writing) {
      hexdump(chp, addr, len > 1088U ? 1088U : len);
    }
    return;
  }

  chprintf(chp, "usage: nand info|erase <blk>|read <addr> <blk> <page> [len] [raw]|write <addr> <blk> <page> [len] [raw]\r\n");
}

#if IMX23_HELLO_SHELL_ONLY
static void cmd_nandprobe(BaseSequentialStream *chp, int argc, char *argv[]) {
  static uint8_t data[IMX23_NAND_MAX_PAGE_SIZE];
  static uint8_t oob[IMX23_NAND_MAX_OOB_SIZE];
  const imx23_nand_geo_t *g = &IMX23NAND1.geo;
  uint32_t page;
  int rc;

  bool scratch = (argc >= 1 && strcmp(argv[0], "scratch") == 0);

  if (!scratch && (argc > 1 || (argc == 1 && strcmp(argv[0], "scan") != 0))) {
    chprintf(chp, "usage: nandprobe [scan|scratch [block]]\r\n");
    return;
  }
  if (lcd_test_started || lvgl_test_started) {
    chprintf(chp, "NAND shares LCD pins; reset before probing\r\n");
    return;
  }

  if (!IMX23NAND1.probed) {
    chprintf(chp, "NAND: initializing controller and reading ID...\r\n");
    rc = imx23_nand_probe(&IMX23NAND1, 0U);
    if (g->id_len != 0U) {
      chprintf(chp, "ID: %02x %02x %02x %02x %02x %02x %02x %02x\r\n",
               g->id[0], g->id[1], g->id[2], g->id[3],
               g->id[4], g->id[5], g->id[6], g->id[7]);
    }
    if (rc != IMX23_NAND_OK) {
      chprintf(chp, "probe failed: %d, APBH CTRL2=0x%08lx SEMA=0x%08lx\r\n",
               rc, (unsigned long)IMX23_REG(IMX23_APBH_CTRL2),
               (unsigned long)IMX23_REG(IMX23_DMA_CH_SEMA(IMX23_DMA_APBH,
                                                          IMX23_DMA_CH_GPMI0)));
      return;
    }
  }
  else {
    chprintf(chp, "ID: %02x %02x %02x %02x %02x %02x %02x %02x\r\n",
             g->id[0], g->id[1], g->id[2], g->id[3],
             g->id[4], g->id[5], g->id[6], g->id[7]);
  }
  chprintf(chp, "%s: page %lu + %lu OOB, %lu pages/block, %lu blocks, BCH %u bits/512\r\n",
           g->name, (unsigned long)g->page_size, (unsigned long)g->oob_size,
           (unsigned long)g->pages_per_block, (unsigned long)g->blocks,
           g->ecc_strength);
  if (argc == 0) {
    return;
  }

  if (scratch) {
    /* Destructive: erase/program/read back one scratch block. */
    static uint8_t wr[IMX23_NAND_MAX_PAGE_SIZE];
    uint32_t blk, i, pg, base;
    int corrected = 0, rc2;

    if (!IMX23NAND1.ready) {
      rc = imx23_nand_scan(&IMX23NAND1);
      if (rc != IMX23_NAND_OK) {
        chprintf(chp, "scan failed: %d\r\n", rc);
        return;
      }
    }
    if (argc >= 2) {
      blk = (uint32_t)strtoul(argv[1], NULL, 0);
    }
    else {
      for (blk = g->blocks - 1U; blk > 64U && imx23_nand_is_bad(&IMX23NAND1, blk); blk--) {
      }
    }
    if (blk < 64U || blk >= g->blocks || imx23_nand_is_bad(&IMX23NAND1, blk)) {
      chprintf(chp, "block %lu refused (boot area, range or bad)\r\n", (unsigned long)blk);
      return;
    }
    base = blk * g->pages_per_block;
    chprintf(chp, "scratch block %lu (first page %lu)\r\n", (unsigned long)blk, (unsigned long)base);

    rc = imx23_nand_erase_block(&IMX23NAND1, blk);
    chprintf(chp, "erase: %d\r\n", rc);
    if (rc != IMX23_NAND_OK) {
      return;
    }
    rc = imx23_nand_read_page_raw(&IMX23NAND1, base, data, oob);
    for (i = 0U; rc == IMX23_NAND_OK && i < g->page_size; i++) {
      if (data[i] != 0xFFU) {
        break;
      }
    }
    chprintf(chp, "erased raw read: %d, %s\r\n", rc,
             (rc == IMX23_NAND_OK && i == g->page_size) ? "all FF" : "NOT FF");

    for (i = 0U; i < g->page_size; i++) {
      wr[i] = (uint8_t)(i * 7U + (i >> 8));
    }
    /* Page 0: BCH. Page 1: raw program with the same pattern. */
    rc = imx23_nand_write_page(&IMX23NAND1, base, wr, NULL);
    chprintf(chp, "BCH write: %d\r\n", rc);
    if (rc == IMX23_NAND_ERR_IO) {
      chprintf(chp, "fail: CMD=%08lx BAR=%08lx SEMA=%08lx NXT=%08lx CTRL0=%08lx STAT=%08lx DEBUG=%08lx APBH1=%08lx\r\n",
               (unsigned long)IMX23NAND1.fail_regs[0], (unsigned long)IMX23NAND1.fail_regs[1],
               (unsigned long)IMX23NAND1.fail_regs[2], (unsigned long)IMX23NAND1.fail_regs[3],
               (unsigned long)IMX23NAND1.fail_regs[4], (unsigned long)IMX23NAND1.fail_regs[5],
               (unsigned long)IMX23NAND1.fail_regs[6], (unsigned long)IMX23NAND1.fail_regs[7]);
      return;
    }
    memset(data, 0, g->page_size);
    rc2 = imx23_nand_read_page(&IMX23NAND1, base, data, NULL, &corrected);
    chprintf(chp, "BCH read: %d, corrected %d, %s\r\n", rc2, corrected,
             memcmp(wr, data, g->page_size) == 0 ? "MATCH" : "MISMATCH");
    if (rc2 == IMX23_NAND_OK && memcmp(wr, data, g->page_size) != 0) {
      for (i = 0U; i < g->page_size && wr[i] == data[i]; i++) {
      }
      chprintf(chp, "first mismatch at %lu\r\n", (unsigned long)i);
    }
    pg = base + 1U;
    memset(oob, 0xA5, sizeof oob);
    rc = imx23_nand_write_page_raw(&IMX23NAND1, pg, wr, oob);
    chprintf(chp, "raw write: %d\r\n", rc);
    memset(data, 0, g->page_size);
    memset(oob, 0, sizeof oob);
    rc2 = imx23_nand_read_page_raw(&IMX23NAND1, pg, data, oob);
    chprintf(chp, "raw read: %d, data %s, oob[0]=%02x\r\n", rc2,
             memcmp(wr, data, g->page_size) == 0 ? "MATCH" : "MISMATCH", oob[0]);

    rc = imx23_nand_erase_block(&IMX23NAND1, blk);
    chprintf(chp, "final erase: %d\r\n", rc);
    return;
  }

  chprintf(chp, "Scanning bad-block markers; this may take a while...\r\n");
  rc = imx23_nand_scan(&IMX23NAND1);
  if (rc != IMX23_NAND_OK) {
    chprintf(chp, "scan failed: %d, APBH CTRL2=0x%08lx SEMA=0x%08lx\r\n",
             rc, (unsigned long)IMX23_REG(IMX23_APBH_CTRL2),
             (unsigned long)IMX23_REG(IMX23_DMA_CH_SEMA(IMX23_DMA_APBH,
                                                        IMX23_DMA_CH_GPMI0)));
    return;
  }
  chprintf(chp, "Scan: %lu good, %lu bad blocks\r\n",
           (unsigned long)g->good_blocks,
           (unsigned long)(g->blocks - g->good_blocks));
  for (page = 0U; page < 2U; page++) {
    rc = imx23_nand_read_oob_raw(&IMX23NAND1, page, oob);
    chprintf(chp, "page %lu raw OOB: %d\r\n", (unsigned long)page, rc);
    if (rc != IMX23_NAND_OK) {
      return;
    }
    hexdump(chp, oob, g->oob_size < 64U ? g->oob_size : 64U);
  }
  rc = imx23_nand_read_page_raw(&IMX23NAND1, 0U, data, NULL);
  chprintf(chp, "page 0 raw data: %d\r\n", rc);
  if (rc != IMX23_NAND_OK) {
    return;
  }
  hexdump(chp, data, 64U);
  {
    int corrected = 0;
    rc = imx23_nand_read_page(&IMX23NAND1, 0U, data, NULL, &corrected);
    chprintf(chp, "page 0 BCH data: %d, corrected: %d%s\r\n", rc, corrected,
             (rc == IMX23_NAND_ERR_ECC) ?
             " (expected if page 0 holds a ROM NCB, which is not BCH)" : "");
    if (rc == IMX23_NAND_OK) {
      hexdump(chp, data, 64U);
    }
  }
}
#endif

/* "exec <lfs path> <loadaddr> [entry_off]" - load a flat binary from the
   ramdisk/LittleFS into SDRAM and jump to it. The binary must be linked for
   exactly <loadaddr> (objcopy -O binary); entry = loadaddr + entry_off
   (default 0). Caches are disabled in this port, so no cache maintenance is
   needed. The payload runs on a dedicated 16KB stack and normally never
   returns. */
static void (*exec_entry)(void);
static THD_WORKING_AREA(exec_wa, 16384U);

static THD_FUNCTION(exec_thread, arg) {

  (void)arg;
  chRegSetThreadName("exec");
  exec_entry();
  chThdExit(MSG_OK);
}

static void cmd_exec(BaseSequentialStream *chp, int argc, char *argv[]) {
  lfs_t *lfs;
  lfs_file_t f;
  lfs_ssize_t sz, n;
  uint32_t addr, entry_off = 0U, done = 0U;
  uint8_t buf[512U];
  void (*entry)(void);

  if (argc < 3U) {
    chprintf(chp, "usage: exec <lfs path> <loadaddr hex> [entry_off]\r\n");
    return;
  }
  if (!nand_lfs.mounted) {
    chprintf(chp, "lfs not mounted\r\n");
    return;
  }
  lfs = nand_lfs_handle(&nand_lfs);
  addr = (uint32_t)strtoul(argv[2], NULL, 0);
  if (argc >= 4U) {
    entry_off = (uint32_t)strtoul(argv[3], NULL, 0);
  }
  /* Safety: target must be inside SDRAM and below the stack top. */
  if (addr < 0x40000000U || addr >= 0x40000000U + IMX23_RAM_SIZE) {
    chprintf(chp, "exec: 0x%08lx outside SDRAM\r\n", (unsigned long)addr);
    return;
  }
  if (lfs_file_open(lfs, &f, argv[1], LFS_O_RDONLY) != LFS_ERR_OK) {
    chprintf(chp, "exec: cannot open %s\r\n", argv[1]);
    return;
  }
  sz = lfs_file_size(lfs, &f);
  if (addr + (uint32_t)sz > 0x40000000U + IMX23_RAM_SIZE) {
    chprintf(chp, "exec: image too big for SDRAM\r\n");
    lfs_file_close(lfs, &f);
    return;
  }
  while (done < (uint32_t)sz) {
    n = lfs_file_read(lfs, &f, buf, sizeof(buf));
    if (n <= 0) {
      break;
    }
    memcpy((void *)(uintptr_t)(addr + done), buf, (size_t)n);
    done += (uint32_t)n;
  }
  lfs_file_close(lfs, &f);
  chprintf(chp, "exec: loaded %lu bytes at 0x%08lx, jumping to 0x%08lx\r\n",
           (unsigned long)done, (unsigned long)addr,
           (unsigned long)(addr + entry_off));
  /* Drain the console TX so the message is out before we jump. */
  if (!cli_syslog_flush()) {
    chprintf(chp, "exec: console flush failed\r\n");
    return;
  }
  /* Run the payload on a dedicated large stack (the shell thread's 1KB
     working area is too small for a UI app). The payload normally never
     returns; if it does, the thread exits and the shell resumes. */
  exec_entry = (void (*)(void))(uintptr_t)(addr + entry_off);
  chThdCreateStatic(exec_wa, sizeof(exec_wa), NORMALPRIO, exec_thread, NULL);
  chThdSleepMilliseconds(100U);   /* let the payload start */
  chprintf(chp, "exec: target returned\r\n");
}

#if IMX23_HELLO_SHELL_ONLY && defined(BOARD_ENC28J60)
static void cmd_cp(BaseSequentialStream *chp, int argc, char *argv[]) {
  bool force = false;
  const char *src, *dst;

  if (argc == 3 && strcmp(argv[0], "-f") == 0) {
    force = true;
    argc--;
    argv++;
  }
  if (argc != 2) {
    chprintf(chp, "usage: cp [-f] ram:<name> lfs:<path> | cp [-f] lfs:<path> ram:<name>\r\n");
    return;
  }
  if (!nand_lfs.mounted) {
    chprintf(chp, "cp: LittleFS not mounted\r\n");
    return;
  }
  src = argv[0];
  dst = argv[1];
  if (strncmp(src, "ram:", 4U) == 0 && strncmp(dst, "lfs:", 4U) == 0) {
    ramfs_copy_lfs(chp, nand_lfs_handle(&nand_lfs), true, src + 4, dst + 4,
                   force);
  }
  else if (strncmp(src, "lfs:", 4U) == 0 && strncmp(dst, "ram:", 4U) == 0) {
    ramfs_copy_lfs(chp, nand_lfs_handle(&nand_lfs), false, dst + 4, src + 4,
                   force);
  }
  else {
    chprintf(chp, "cp: use one ram: path and one lfs: path\r\n");
  }
}

static void cmd_sha256sum(BaseSequentialStream *chp, int argc, char *argv[]) {
  if (argc != 1) {
    chprintf(chp, "usage: sha256sum ram:<name>|lfs:<path>\r\n");
    return;
  }
  if (strncmp(argv[0], "ram:", 4U) == 0) {
    ramfs_sha256sum(chp, NULL, argv[0] + 4, argv[0]);
  }
  else if (strncmp(argv[0], "lfs:", 4U) == 0) {
    if (!nand_lfs.mounted) {
      chprintf(chp, "sha256sum: LittleFS not mounted\r\n");
      return;
    }
    ramfs_sha256sum(chp, nand_lfs_handle(&nand_lfs), argv[0] + 4, argv[0]);
  }
  else {
    chprintf(chp, "sha256sum: use a ram: or lfs: path\r\n");
  }
}
#endif

/* lfs mount [format] | lfs ls [path] | lfs cat <path> | lfs write <path> <text> |
   lfs rm <path> | lfs unmount                                             */
static void cmd_lfs(BaseSequentialStream *chp, int argc, char *argv[]) {
  lfs_t *lfs;
  int rc;

#if defined(NAND_REMAP_TEST)
  if (argc == 1U && strcmp(argv[0], "remap-scan") == 0) {
    if (nand_lfs.mounted) {
      chprintf(chp, "unmount lfs before scanning\r\n");
      return;
    }
    rc = nand_ensure();
    if (rc == IMX23_NAND_OK) {
      rc = nand_remap_test_scan(chp, &IMX23NAND1);
    }
    chprintf(chp, "remap scan: %s (%d)\r\n", rc == 0 ? "OK" : "FAILED", rc);
    return;
  }
  if (argc >= 1U &&
      (strcmp(argv[0], "remap-mount") == 0 ||
       strcmp(argv[0], "remap-format") == 0)) {
    bool format = strcmp(argv[0], "remap-format") == 0;

    if ((format && (argc != 2U || strcmp(argv[1], "yes") != 0)) ||
        (!format && argc != 1U)) {
      chprintf(chp, "usage: lfs remap-mount | lfs remap-format yes\r\n");
      return;
    }
    if (nand_lfs.mounted) {
      chprintf(chp, "lfs already mounted\r\n");
      return;
    }
    rc = nand_ensure();
    if (rc == IMX23_NAND_OK) {
      chprintf(chp, "experimental remap: physical blocks 8128-8191; disposable data only\r\n");
      rc = nand_remap_test_mount(&nand_lfs, &IMX23NAND1, format);
    }
    chprintf(chp, "lfs remap: %s (%d)\r\n", rc == 0 ? "OK" : "FAILED", rc);
    return;
  }
  if (argc >= 1U && strcmp(argv[0], "mount") == 0) {
    chprintf(chp, "legacy mount disabled in remap test build\r\n");
    return;
  }
#endif
  if (argc < 1U) {
    chprintf(chp, "usage: lfs mount [format]|ls [path]|cat <path>|write <path> <text>|rm <path>|unmount\r\n");
    return;
  }

  if (strcmp(argv[0], "mount") == 0) {
    static const uint8_t evk_nand_id[] = {0xecU, 0xd7U, 0xd5U,
                                          0x29U, 0x38U, 0x41U};
    bool format = (argc >= 2U && strcmp(argv[1], "format") == 0);
    const imx23_nand_geo_t *g;
    uint32_t base, blocks;

    rc = nand_ensure();
    if (rc != IMX23_NAND_OK) {
      chprintf(chp, "nand init failed: %d\r\n", rc);
      return;
    }
    base = lfs_base_lblock();
    blocks = nand_bd_lblocks(&IMX23NAND1);
    if (base >= blocks) {
      chprintf(chp, "lfs mount: no blocks after boot reserve\r\n");
      return;
    }
    g = imx23_nand_geo(&IMX23NAND1);
    if (g->id_len >= sizeof(evk_nand_id) &&
        memcmp(g->id, evk_nand_id, sizeof(evk_nand_id)) == 0) {
      chprintf(chp, "WARNING: dist3 does not match this NAND's page pairs; power loss can corrupt data\r\n");
      rc = nand_lfs_mount_dist3(&nand_lfs, &nand_bd, base, blocks - base,
                                format);
    }
    else {
      rc = nand_lfs_mount(&nand_lfs, &nand_bd, base, blocks - base, format);
    }
    chprintf(chp, "lfs mount: %s (%d)\r\n",
             rc == LFS_ERR_OK ? "OK" : "FAILED", rc);
    return;
  }

  if (!nand_lfs.mounted) {
    chprintf(chp, "lfs not mounted\r\n");
    return;
  }
  lfs = nand_lfs_handle(&nand_lfs);

  if (strcmp(argv[0], "ls") == 0) {
    const char *path = (argc >= 2U) ? argv[1] : "/";
    lfs_dir_t dir;
    struct lfs_info info;
    rc = lfs_dir_open(lfs, &dir, path);
    if (rc != LFS_ERR_OK) {
      chprintf(chp, "ls %s: %d\r\n", path, rc);
      return;
    }
    chprintf(chp, "%s:\r\n", path);
    while ((rc = lfs_dir_read(lfs, &dir, &info)) > 0) {
      chprintf(chp, "  %s %s %lu bytes\r\n",
               info.type == LFS_TYPE_DIR ? "dir " : "file",
               info.name, (unsigned long)info.size);
    }
    lfs_dir_close(lfs, &dir);
    return;
  }

  if (strcmp(argv[0], "cat") == 0 && argc >= 2U) {
    lfs_file_t f;
    uint8_t buf[128];
    lfs_ssize_t n;
    rc = lfs_file_open(lfs, &f, argv[1], LFS_O_RDONLY);
    if (rc != LFS_ERR_OK) {
      chprintf(chp, "cat %s: %d\r\n", argv[1], rc);
      return;
    }
    while ((n = lfs_file_read(lfs, &f, buf, sizeof(buf))) > 0) {
      streamWrite(chp, buf, (size_t)n);
    }
    chprintf(chp, "\r\n");
    lfs_file_close(lfs, &f);
    return;
  }

  if (strcmp(argv[0], "write") == 0 && argc >= 3U) {
    lfs_file_t f;
    rc = lfs_file_open(lfs, &f, argv[1], LFS_O_WRONLY | LFS_O_CREAT | LFS_O_TRUNC);
    if (rc != LFS_ERR_OK) {
      chprintf(chp, "write %s: %d\r\n", argv[1], rc);
      return;
    }
    {
      int i;
      for (i = 2; i < argc; i++) {
        lfs_file_write(lfs, &f, argv[i], (lfs_size_t)strlen(argv[i]));
        if (i + 1 < argc) {
          lfs_file_write(lfs, &f, " ", 1U);
        }
      }
      lfs_file_write(lfs, &f, "\r\n", 2U);
    }
    lfs_file_close(lfs, &f);
    chprintf(chp, "wrote %s\r\n", argv[1]);
    return;
  }

  if (strcmp(argv[0], "rm") == 0 && argc >= 2U) {
    rc = lfs_remove(lfs, argv[1]);
    chprintf(chp, "rm %s: %d\r\n", argv[1], rc);
    return;
  }

  if (strcmp(argv[0], "unmount") == 0) {
    rc = nand_lfs_unmount(&nand_lfs);
    chprintf(chp, "lfs unmount: %d\r\n", rc);
    return;
  }

  chprintf(chp, "usage: lfs mount [format]|ls [path]|cat <path>|write <path> <text>|rm <path>|unmount\r\n");
}

/*
 * "sbtool [lfs-in [lfs-out]]" - repack a firmware image for NAND boot.
 *
 * The distributed image is AES-128-CBC (zero IV) encrypted with the
 * well-known all-zero key. sbtool decrypts it with that key and
 * re-encrypts it with the device-unique DCP key (OTP-derived) into the
 * output file (AES-128-CBC, zero IV). Feed the output file to
 * kobs-ng/elftosb on the host to build the .sb bootstream that programs
 * NAND flash; the BootROM/DCP on this device decrypts it with the same
 * unique key.
 *
 * Defaults: in = update.bin, out =
 * update_enc.bin.
 */
static void cmd_sbtool(BaseSequentialStream *chp, int argc, char *argv[]) {
  static const uint8_t zero_key[16] = { 0 };
  const char *in_name  = (argc >= 1U) ? argv[0] : "update.bin";
  const char *out_name = (argc >= 2U) ? argv[1] : "update_enc.bin";
  uint8_t *in = NULL, *tmp = NULL, *out = NULL;
  uint8_t iv_in[16], iv_out[16];
  lfs_file_t fi, fo;
  lfs_ssize_t n;
  uint32_t total = 0U;
  int rc = MXS_DCP_OK;

  if (!nand_lfs.mounted) {
    chprintf(chp, "lfs not mounted\r\n");
    return;
  }
  if (mxs_dcp_init(&MXSDCP1) != MXS_DCP_OK) {
    chprintf(chp, "dcp init failed\r\n");
    return;
  }

  in  = malloc(MXS_DCP_CHUNK);
  tmp = malloc(MXS_DCP_CHUNK);
  out = malloc(MXS_DCP_CHUNK);
  if (in == NULL || tmp == NULL || out == NULL) {
    chprintf(chp, "out of memory\r\n");
    goto done;
  }
  if (lfs_file_open(&nand_lfs.lfs, &fi, in_name, LFS_O_RDONLY) != LFS_ERR_OK) {
    chprintf(chp, "cannot open %s\r\n", in_name);
    rc = MXS_DCP_ERR_HW;
    goto done;
  }
  if (lfs_file_open(&nand_lfs.lfs, &fo, out_name,
                    LFS_O_WRONLY | LFS_O_CREAT | LFS_O_TRUNC) != LFS_ERR_OK) {
    chprintf(chp, "cannot create %s\r\n", out_name);
    lfs_file_close(&nand_lfs.lfs, &fi);
    rc = MXS_DCP_ERR_HW;
    goto done;
  }

  memset(iv_in, 0, sizeof(iv_in));      /* CBC, zero IV on both sides */
  memset(iv_out, 0, sizeof(iv_out));
  while ((n = lfs_file_read(&nand_lfs.lfs, &fi, in, MXS_DCP_CHUNK)) > 0) {
    uint32_t len = (uint32_t)n;
    uint32_t pad = (16U - (len % 16U)) % 16U;
    uint8_t ct_blk[16];

    if (pad != 0U) {                    /* pad final chunk to AES block */
      memset(in + len, 0xFF, pad);
      len += pad;
    }
    memcpy(ct_blk, in + len - 16U, 16U);  /* save last ciphertext block */
    /* decrypt with the zero distribution key (input CBC chain) */
    rc = mxs_dcp_aes128(&MXSDCP1, in, tmp, len, zero_key,
                          MXS_DCP_KEY_SLOT(0), false, true, iv_in);
    if (rc != MXS_DCP_OK) {
      break;
    }
    /* re-encrypt with the device-unique key (output CBC chain) */
    rc = mxs_dcp_aes128(&MXSDCP1, tmp, out, len, NULL,
                          MXS_DCP_KEY_UNIQUE, true, true, iv_out);
    if (rc != MXS_DCP_OK) {
      break;
    }
    if (lfs_file_write(&nand_lfs.lfs, &fo, out, len) != (lfs_ssize_t)len) {
      rc = MXS_DCP_ERR_HW;
      break;
    }
    total += len;
    memcpy(iv_in, ct_blk, 16U);
    memcpy(iv_out, out + len - 16U, 16U);
  }
  if (n < 0) {
    rc = MXS_DCP_ERR_HW;              /* read error */
  }
  lfs_file_close(&nand_lfs.lfs, &fo);
  lfs_file_close(&nand_lfs.lfs, &fi);

  chprintf(chp, "sbtool %s -> %s: %s, %lu bytes (AES-128-CBC zero key -> "
           "device-unique DCP key)\r\n",
           in_name, out_name, rc == MXS_DCP_OK ? "OK" : "FAILED",
           (unsigned long)total);

done:
  free(in);
  free(tmp);
  free(out);
}
#endif /* BOARD_IMX23_EVK */

/*
 * "dcp ..." - DCP hardware crypto: info | sha256 <text> | aes selftest |
 *             unique roundtrip | reencrypt (zero-key -> device-unique key).
 */
static void cmd_dcp(BaseSequentialStream *chp, int argc, char *argv[]) {
  static const uint8_t fips_key[16] = {
    0x00,0x01,0x02,0x03,0x04,0x05,0x06,0x07,
    0x08,0x09,0x0a,0x0b,0x0c,0x0d,0x0e,0x0f
  };
  static const uint8_t fips_pt[16] = {
    0x00,0x11,0x22,0x33,0x44,0x55,0x66,0x77,
    0x88,0x99,0xaa,0xbb,0xcc,0xdd,0xee,0xff
  };
  static const uint8_t fips_ct[16] = {
    0x69,0xc4,0xe0,0xd8,0x6a,0x7b,0x04,0x30,
    0xd8,0xcd,0xb7,0x80,0x70,0xb4,0xc5,0x5a
  };
  /* SHA-256("abc") */
  static const uint8_t sha_abc[32] = {
    0xba,0x78,0x16,0xbf,0x8f,0x01,0xcf,0xea,0x41,0x41,0x40,0xde,0x5d,0xae,
    0x22,0x23,0xb0,0x03,0x61,0xa3,0x96,0x17,0x7a,0x9c,0xb4,0x10,0xff,0x61,
    0xf2,0x00,0x15,0xad
  };
  uint8_t buf[64U];
  int rc;
  unsigned i;

  if (mxs_dcp_init(&MXSDCP1) != MXS_DCP_OK) {
    chprintf(chp, "dcp init failed\r\n");
    return;
  }

  if (argc < 1U) {
    chprintf(chp, "usage: dcp info|sha256 <text>|aes|aes-enc <hexkey> <hexdata>|unique|reencrypt\r\n");
    return;
  }

  if (strcmp(argv[0], "info") == 0) {
    chprintf(chp, "DCP capability1 = 0x%08lx (AES128=%lu SHA1=%lu SHA256=%lu)\r\n",
             (unsigned long)IMX23_REG(MXS_DCP_CAPABILITY1),
             (unsigned long)(IMX23_REG(MXS_DCP_CAPABILITY1) & 1U),
             (unsigned long)((IMX23_REG(MXS_DCP_CAPABILITY1) >> 16) & 1U),
             (unsigned long)((IMX23_REG(MXS_DCP_CAPABILITY1) >> 16) & 4U));
    return;
  }

  if (strcmp(argv[0], "sha256") == 0) {
    const char *msg = (argc >= 2U) ? argv[1] : "abc";
    rc = mxs_dcp_sha256(&MXSDCP1, (const uint8_t *)msg, strlen(msg), buf);
    chprintf(chp, "sha256(\"%s\") rc=%d: ", msg, rc);
    for (i = 0U; i < 32U; i++) {
      chprintf(chp, "%02x", buf[i]);
    }
    chprintf(chp, "\r\n%s\r\n",
             (memcmp(buf, sha_abc, 32U) == 0 && strcmp(msg, "abc") == 0)
             ? "SELFTEST OK" : "");
    return;
  }

  if (strcmp(argv[0], "aes") == 0) {
    uint8_t ct[16], pt[16];
    rc = mxs_dcp_aes128(&MXSDCP1, fips_pt, ct, 16U, fips_key, 0U,
                          true, false, NULL);
    if (rc != MXS_DCP_OK || memcmp(ct, fips_ct, 16U) != 0U) {
      chprintf(chp, "AES-128-ECB encrypt FAILED rc=%d\r\n", rc);
      return;
    }
    rc = mxs_dcp_aes128(&MXSDCP1, ct, pt, 16U, fips_key, 0U,
                          false, false, NULL);
    chprintf(chp, "AES-128-ECB %s\r\n",
             (rc == MXS_DCP_OK && memcmp(pt, fips_pt, 16U) == 0U)
             ? "SELFTEST OK" : "FAILED");
    return;
  }

  if (strcmp(argv[0], "unique") == 0) {
    uint8_t ct[16], pt[16];
    memcpy(buf, fips_pt, 16U);
    rc = mxs_dcp_aes128(&MXSDCP1, buf, ct, 16U, NULL,
                          MXS_DCP_KEY_UNIQUE, true, false, NULL);
    if (rc != MXS_DCP_OK) {
      chprintf(chp, "unique-key encrypt FAILED rc=%d\r\n", rc);
      return;
    }
    rc = mxs_dcp_aes128(&MXSDCP1, ct, pt, 16U, NULL,
                          MXS_DCP_KEY_UNIQUE, false, false, NULL);
    chprintf(chp, "device-unique-key roundtrip %s\r\n",
             (rc == MXS_DCP_OK && memcmp(pt, buf, 16U) == 0U)
             ? "OK" : "FAILED");
    return;
  }

  if (strcmp(argv[0], "reencrypt") == 0) {
    /* Decrypt with the all-zero distribution key, re-encrypt with the
       device-unique DCP key (CBC, zero IV). */
    static const uint8_t zero_key[16] = { 0 };
    static const uint8_t iv[16] = { 0 };
    uint8_t ct[16], pt[16];
    memcpy(ct, fips_pt, 16U);   /* pretend this is the zero-key ciphertext */
    rc = mxs_dcp_aes128(&MXSDCP1, ct, pt, 16U, zero_key, 0U,
                          false, true, iv);
    if (rc != MXS_DCP_OK) {
      chprintf(chp, "zero-key decrypt FAILED rc=%d\r\n", rc);
      return;
    }
    rc = mxs_dcp_aes128(&MXSDCP1, pt, ct, 16U, NULL,
                          MXS_DCP_KEY_UNIQUE, true, true, iv);
    chprintf(chp, "reencrypt zero->unique %s (rc=%d)\r\n",
             rc == MXS_DCP_OK ? "OK" : "FAILED", rc);
    return;
  }

  chprintf(chp, "unknown dcp command\r\n");
}

#if HAL_USE_USB && IMX23_HELLO_SHELL_ONLY
static void cmd_usbnet(BaseSequentialStream *chp, int argc, char *argv[]);
#if USB_RNDIS_USE_SERIAL
static void cmd_usbserial(BaseSequentialStream *chp, int argc, char *argv[]);
#endif
#endif

#if defined(GDB_EXCEPTION_TEST)
extern bool gdb_arm_capture_test(void);
extern bool gdb_arm_thumb_capture_test(void);
extern bool gdb_arm_privileged_capture_test(uint32_t mode);
static void cmd_gdbexception(BaseSequentialStream *chp, int argc, char *argv[]) {
  bool arm_ok, thumb_ok, fiq_ok, irq_ok, svc_ok, abt_ok;
  (void)argv;
  if (argc != 0) {
    chprintf(chp, "usage: gdbexception\r\n");
    return;
  }
  arm_ok = gdb_arm_capture_test();
  thumb_ok = gdb_arm_thumb_capture_test();
  fiq_ok = gdb_arm_privileged_capture_test(0x11U);
  irq_ok = gdb_arm_privileged_capture_test(0x12U);
  svc_ok = gdb_arm_privileged_capture_test(0x13U);
  abt_ok = gdb_arm_privileged_capture_test(0x17U);
  chprintf(chp, "ARM exception capture: %s, Thumb: %s, FIQ: %s, IRQ: %s, SVC: %s, ABT: %s\r\n",
           arm_ok ? "OK" : "FAILED", thumb_ok ? "OK" : "FAILED",
           fiq_ok ? "OK" : "FAILED", irq_ok ? "OK" : "FAILED",
           svc_ok ? "OK" : "FAILED", abt_ok ? "OK" : "FAILED");
}
#endif

#if defined(GDB_USB_INSPECT)
extern void gdb_usb_inspect_command(BaseSequentialStream *chp, int argc,
                                    char *argv[]);
#endif

static const ShellCommand commands[] = {
  { "devmem", cli_cmd_devmem },
  CLI_SYSLOG_SHELL_CMD
#if defined(GDB_EXCEPTION_TEST)
  { "gdbexception", cmd_gdbexception },
#endif
#if defined(GDB_USB_INSPECT)
  { "gdbinspect", gdb_usb_inspect_command },
#endif
#if defined(BOARD_IMX23_EVK) && IMX23_HELLO_SHELL_ONLY
#if HAL_USE_USB
  { "usbnet", cmd_usbnet },
#if USB_RNDIS_USE_SERIAL
  { "usbserial", cmd_usbserial },
#endif
#endif
  { "fbtest", cmd_fbtest },
  { "lvgltest", cmd_lvgltest },
  { "touchstat", cmd_touchstat },
  { "adc", cmd_adc },
  { "nandprobe", cmd_nandprobe },
  { "nand", cmd_nand },
  { "lfs", cmd_lfs },
#if defined(BOARD_ENC28J60)
  { "cp", cmd_cp },
  { "sha256sum", cmd_sha256sum },
  { "encprobe", imx23_enc_cmd_probe },
  { "encarp", imx23_enc_cmd_arp_probe },
  { "encnet", imx23_enc_cmd_start },
  { "ifconfig", imx23_enc_cmd_ifconfig },
  { "arp", imx23_enc_cmd_arp },
  { "ping", imx23_enc_cmd_ping },
  { "tftp", imx23_enc_cmd_tftp },
  { "ramfs", ramfs_cmd },
  { "settings", imx23_settings_cmd },
#endif
#endif
#if !IMX23_HELLO_SHELL_ONLY
  { "freq", cmd_freq },
  { "tone", cmd_tone },
#if defined(BOARD_ENC28J60)
  { "mac", cmd_mac },
#endif
#if defined(BOARD_IMX23_EVK)
  { "backlight", cmd_backlight },
  { "pxp", cmd_pxp },
  { "nand", cmd_nand },
  { "lfs", cmd_lfs },
  { "exec", cmd_exec },
  { "adc", cmd_adc },
  { "keypad", cmd_keypad },
  { "sbtool", cmd_sbtool },
#endif
  { "dcp", cmd_dcp },
#if HAL_USE_USB
  /* lwIP network commands (also reachable over telnetd). */
  { "ifconfig", net_shell_cmd_ifconfig },
  { "dhcpc",    net_shell_cmd_dhcpc },
  { "ping",     net_shell_cmd_ping },
  { "arp",      net_shell_cmd_arp },
  { "ntp",      net_shell_cmd_ntp },
  { "slip",     net_shell_cmd_slip },
#endif
#endif /* !IMX23_HELLO_SHELL_ONLY */
  { NULL, NULL }
};

static char shell_history[SHELL_MAX_HIST_BUFF];
/* Sized for every registered command plus help and the NULL terminator. */
static char *shell_completions[64];
static ShellConfig shell_cfg = {
  .sc_channel  = NULL,
  .sc_commands = commands,
  .sc_histbuf  = shell_history,
  .sc_histsize = sizeof(shell_history),
  .sc_completion = shell_completions,
};

#if IMX23_HELLO_SHELL_ONLY && defined(BOARD_IMX23_EVK)
static THD_WORKING_AREA(waShell, 8192);
#else
static THD_WORKING_AREA(waShell, 1024);
#endif

/*
 * Application entry point.
 */
#if HAL_USE_USB
/* USB RNDIS gadget + lwIP netif (static 192.168.201.2/24). */
static usb_rndis_t    rndis1;
static usb_net_lwip_t usbnet1;
static const uint8_t  usb_host_mac[6] = { 0x02U, 0x00U, 0x00U, 0x00U, 0x00U, 0x01U };
static const uint8_t  usb_device_mac[6] = { 0x02U, 0x00U, 0x00U, 0x00U, 0x00U, 0x02U };
static bool usbnet_started;
static bool usbnet_attempted;

static bool usb_net_start(void) {
  ip4_addr_t ip, nm, gw;
  err_t err;

  if (usbnet_started) return true;
  if (usbnet_attempted || !imx23_lwip_start()) return false;
  usbnet_attempted = true;

  ip4addr_aton("192.168.201.2", &ip);
  ip4addr_aton("255.255.255.0", &nm);
  ip4addr_aton("192.168.201.1", &gw);

  usbObjectInit(&USBD1);
  err = usb_net_lwip_init(&usbnet1, &rndis1, &USBD1, usb_device_mac,
                          usb_host_mac, &ip, &nm, &gw,
                          !IMX23_HELLO_SHELL_ONLY);
  if (err != ERR_OK) return false;
#if defined(BOARD_IMX23_EVK) && IMX23_HELLO_SHELL_ONLY
  err = netifapi_netif_common(usb_net_lwip_netif(&usbnet1),
                              imx23_lwip_register_usb_route, NULL);
  if (err != ERR_OK) {
    log_line("USB default route setup failed (%d); reset required", (int)err);
    return false;
  }
#endif
  usbnet_started = true;
  log_line("USB RNDIS gadget started, lwIP netif 192.168.201.2");

  /* Register the application UARTs as lwIP sio devices (for "slip"). */
#if defined(IMX23_SIO_USE_AUART0) && (IMX23_SIO_USE_AUART0 == TRUE)
  sio_sio_register(1U, &SIOD2);
#endif
#if defined(IMX23_SIO_USE_AUART1) && (IMX23_SIO_USE_AUART1 == TRUE)
  sio_sio_register(2U, &SIOD3);
#endif
  return true;
}

#if IMX23_HELLO_SHELL_ONLY
static void cmd_usbnet(BaseSequentialStream *chp, int argc, char *argv[]) {
  (void)argv;
  if (argc != 0) {
    chprintf(chp, "usage: usbnet\r\n");
    return;
  }
  if (usbnet_started) {
    chprintf(chp, "USB RNDIS already started, link %s, RX drops %lu\r\n",
             usb_rndis_link_up(&rndis1) ? "up" : "down",
             (unsigned long)usbnet1.rx_dropped);
    return;
  }
  if (!usb_net_start()) {
    chprintf(chp, "USB RNDIS startup failed; reset required\r\n");
    return;
  }
  chprintf(chp, "USB RNDIS started: 192.168.201.2/24\r\n");
}

#if USB_RNDIS_USE_SERIAL
static void cmd_usbserial(BaseSequentialStream *chp, int argc, char *argv[]) {
  SerialUSBDriver *sdup;
  systime_t start;
  unsigned count = 0U;

  if (argc != 1 || strcmp(argv[0], "echo") != 0) {
    chprintf(chp, "usage: usbserial echo\r\n");
    return;
  }
  if (!usbnet_started) {
    chprintf(chp, "start usbnet first\r\n");
    return;
  }
  sdup = usb_rndis_serial();
  chprintf(chp, "USB serial echo for 10 seconds\r\n");
  start = chVTGetSystemTimeX();
  while (chVTTimeElapsedSinceX(start) < TIME_MS2I(10000)) {
    msg_t c = chnGetTimeout(sdup, TIME_MS2I(100));
    if (c >= 0) {
      if (chnPutTimeout(sdup, (uint8_t)c, TIME_MS2I(1000)) != MSG_OK) {
        chprintf(chp, "USB serial write failed\r\n");
        return;
      }
      count++;
    }
    else if (c != MSG_TIMEOUT) {
      chprintf(chp, "USB serial read failed: %d\r\n", (int)c);
      return;
    }
  }
  chprintf(chp, "USB serial echo complete: %u bytes\r\n", count);
}
#endif
#endif
#endif

#if defined(IMX23_BOOT_TRACE)
void boot_trace_set_console(BaseSequentialStream *console);
#endif

static bool console_flush_device(void) {
  return sioSynchronizeTXEnd(&SIOD1, TIME_INFINITE) == MSG_OK;
}

int main(void) {

  boot_mode = IMX23_REG(IMX23_PINCTRL_DIN(1)) & 0xFU;
  halInit();
  chSysInit();
  tlsfHeapInit();
#if defined(BOARD_IMX23_EVK) && defined(BOARD_ENC28J60) && IMX23_HELLO_SHELL_ONLY
  imx23_settings_init();
#endif

  /* Console / debug serial. */
  sioStart(&SIOD1, &sio_console);
  cli_syslog_init((BaseSequentialStream *)&SIOD1, console_flush_device);
#if defined(IMX23_BOOT_TRACE)
  boot_trace_set_console(cli_syslog_console());
#endif
  shell_cfg.sc_channel = cli_syslog_console();
#if defined(BOARD_IMX23_EVK) && defined(BOARD_ENC28J60) && IMX23_HELLO_SHELL_ONLY
  {
    imx23_settings_t snapshot;
    imx23_settings_snapshot(&snapshot);
    cli_syslog_set_server(&snapshot.syslog_server);
  }
#endif
  log_line("ChibiOS/RT on i.MX23 (%s) ready, CPU = " MHZ_FMT ", Boot = %s",
           BOARD_NAME, MHZ_ARGS(imx23_clock_cpu_hz()),
           boot_source_name(boot_mode));
#if HAL_USE_USB && defined(BOARD_IMX23_EVK) && IMX23_HELLO_SHELL_ONLY
  if (!usb_net_start()) {
    log_line("USB RNDIS startup failed; reset required");
  }
#endif
#if defined(BOARD_IMX23_EVK) && defined(BOARD_ENC28J60) && IMX23_HELLO_SHELL_ONLY
  /* Networking comes up on its own unless we were started from an SD card. */
  if (boot_mode != 0x9U && boot_mode != 0xAU) {
    imx23_enc_cmd_start(cli_syslog_console(), 0, NULL);
  }
#endif

  /* LED. */
  palSetPadMode(BOARD_LED_PORT, BOARD_LED_PAD, PAL_MODE_OUTPUT_PUSHPULL);
  palClearPad(BOARD_LED_PORT, BOARD_LED_PAD);

#if defined(BOARD_IMX23_EVK) && !IMX23_HELLO_SHELL_ONLY
  /* LCD: LVGL port over LCDIF + PXP, backlight PWM2 on GPIO_1_28. */
  lcd_power_on();
  imx23_lvgl_init(&lvgl1, &lcd_timing, lcd_fb, lvgl_draw_buf,
                  IMX23_LCD_WIDTH * 40U, true);
  mxs_lcdif_set_vsync_callback(lcd_vsync_cb);
  imx23_iomux_set_pad(1U, 28U, 0U, 0x4U);
  pwmStart(&PWMD1, &pwm_backlight_cfg);
  pwmEnableChannel(&PWMD1, BOARD_BACKLIGHT_PWM_CHANNEL,
                   BOARD_BACKLIGHT_PWM_PERIOD / 2U);   /* 50% */
  log_line("LCD up: %ux%u @ %lu Hz pixclk", IMX23_LCD_WIDTH, IMX23_LCD_HEIGHT,
           (unsigned long)IMX23_LCD_PIXCLK_HZ);
  lvgl_ui_init();
  imx23_lvgl_start(&lvgl1);
  log_line("LVGL %d.%d.%d started, flushes via PXP",
           LVGL_VERSION_MAJOR, LVGL_VERSION_MINOR, LVGL_VERSION_PATCH);
  {
    static const imx23_lradc_ts_t ts = {
      .x_sense = BOARD_TOUCH_X_SENSE,
      .y_sense = BOARD_TOUCH_Y_SENSE,
      .raw_min = BOARD_TOUCH_RAW_MIN,
      .raw_max = BOARD_TOUCH_RAW_MAX,
      .invert_y = BOARD_TOUCH_INVERT_Y,
    };
    imx23_lvgl_add_touch(&lvgl1, &ts);
    log_line("LVGL touch indev on LRADC (x_sense=%u y_sense=%u)",
             BOARD_TOUCH_X_SENSE, BOARD_TOUCH_Y_SENSE);
  }
#endif

#if defined(BOARD_ENC28J60) && !IMX23_HELLO_SHELL_ONLY
  /* ENC28J60 on SSP0: pinmux SSP0 pads (bank2 pins 0,2-6 func0) + CS gpio. */
  {
    static const struct { uint32_t bank, pin, func; } ssp0_pins[] = {
      { 2U, 0U, 0U }, { 2U, 2U, 0U }, { 2U, 3U, 0U }, { 2U, 4U, 0U },
      { 2U, 5U, 0U }, { 2U, 6U, 0U },
    };
    unsigned i;
    for (i = 0U; i < sizeof(ssp0_pins) / sizeof(ssp0_pins[0]); i++) {
      imx23_iomux_set_pad(ssp0_pins[i].bank, ssp0_pins[i].pin,
                          ssp0_pins[i].func, 0x4U);
    }
    palSetPadMode(GPIOB, BOARD_ENC28J60_CS_PIN, PAL_MODE_OUTPUT_PUSHPULL);
    palSetPad(GPIOB, BOARD_ENC28J60_CS_PIN);   /* CS idle high */
  }
  spiStart(&SPID1, &enc_spi_cfg);
  macStart(&ETHD1, &mac_cfg);
  log_line("ENC28J60 started on SSP0");
#endif

#if HAL_USE_USB && !IMX23_HELLO_SHELL_ONLY
  /* USB RNDIS + lwIP (telnetd/TFTP/HTTP live on top of this netif). */
  if (!usb_net_start()) log_line("USB RNDIS startup failed");
#endif

  /* shell on the debug serial.port. */
  shellInit();
  chThdCreateStatic(waShell, sizeof(waShell), NORMALPRIO + 1,
                    shellThread, (void *)&shell_cfg);

#if HAL_USE_USB && !IMX23_HELLO_SHELL_ONLY
  /* telnetd: same shell command table over TCP port 23 (via RNDIS). */
  telnetdStart(commands);
#endif

#if defined(BOARD_IMX23_EVK) && !IMX23_HELLO_SHELL_ONLY
  log_line("NAND startup and ROM boot writing disabled pending validation");
#endif

  /* Heartbeat with timestamped log. */
  while (true) {
    palTogglePad(BOARD_LED_PORT, BOARD_LED_PAD);
#if IMX23_HELLO_SHELL_ONLY
    /* Keep the shell as the only writer to the synchronized SIO stream. */
#elif defined(BOARD_IMX23_EVK)
    log_line("heartbeat, CPU = " MHZ_FMT ", profile %u, LCD frames = %lu, touch errors = %lu",
             MHZ_ARGS(imx23_clock_cpu_hz()),
             imx23_clock_current_profile(),
             (unsigned long)lcd_frames, (unsigned long)lvgl1.touch_errors);
#else
    log_line("heartbeat, CPU = " MHZ_FMT ", profile %u",
             MHZ_ARGS(imx23_clock_cpu_hz()),
             imx23_clock_current_profile());
#endif
    chThdSleepMilliseconds(2000);
  }

  return 0;
}
