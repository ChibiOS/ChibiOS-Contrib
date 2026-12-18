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

#include <string.h>

#include "ch.h"
#include "hal.h"
#include "board.h"
#include "chprintf.h"
#include "encnet.h"
#include "ramfs.h"
#include "settings.h"
#include "net_shell.h"
#include "syslog.h"
#include "lwip_start.h"

#if defined(BOARD_ENC28J60) && IMX23_HELLO_SHELL_ONLY
#include "lwip/netifapi.h"
#include "lwip/tcpip.h"
#include "lwip/pbuf.h"
#include "lwip/etharp.h"

/*
 * SSP0 shares its pads with the SD card. This probe uses the native chip
 * select and half-duplex PIO, independently of the unverified SPI MAC LLD.
 */
#define ENC_PROBE_CTRL0   (IMX23_SSP0_BASE + 0x00U)
#define ENC_PROBE_TIMING  (IMX23_SSP0_BASE + 0x50U)
#define ENC_PROBE_CTRL1   (IMX23_SSP0_BASE + 0x60U)
#define ENC_PROBE_DATA    (IMX23_SSP0_BASE + 0x70U)
#define ENC_PROBE_STATUS  (IMX23_SSP0_BASE + 0xC0U)
#define ENC_PROBE_LOCK_CS (1U << 27)

static bool encnet_started;
static bool encnet_reset_required;
static uint8_t encnet_mac[6];
static imx23_settings_t encnet_settings;

static bool enc_probe_wait(uint32_t reg, uint32_t mask, uint32_t value) {
  systime_t start = chVTGetSystemTimeX();
  unsigned polls = 0U;

  while ((IMX23_REG(reg) & mask) != value) {
    if (chVTTimeElapsedSinceX(start) >= TIME_MS2I(100U)) {
      return false;
    }
    if (++polls == 128U) {
      polls = 0U;
      chThdSleepMilliseconds(1);
    }
  }
  return true;
}

static bool enc_probe_transfer(const uint8_t *tx, size_t txlen,
                               uint8_t *rx, size_t rxlen) {
  size_t i, total = txlen + rxlen;

  IMX23_REG_SET(ENC_PROBE_CTRL0, ENC_PROBE_LOCK_CS);
  IMX23_REG_CLR(ENC_PROBE_CTRL0, IMX23_SSP_CTRL0_IGNORE_CRC);
  for (i = 0U; i < total; i++) {
    bool read = i >= txlen;

    IMX23_REG_CLR(ENC_PROBE_CTRL0, IMX23_SSP_CTRL0_XFER_COUNT_MASK |
                                    IMX23_SSP_CTRL0_READ);
    IMX23_REG_SET(ENC_PROBE_CTRL0, 1U | (read ? IMX23_SSP_CTRL0_READ : 0U));
    if (i + 1U == total) {
      IMX23_REG_CLR(ENC_PROBE_CTRL0, ENC_PROBE_LOCK_CS);
      IMX23_REG_SET(ENC_PROBE_CTRL0, IMX23_SSP_CTRL0_IGNORE_CRC);
    }
    IMX23_REG_SET(ENC_PROBE_CTRL0, IMX23_SSP_CTRL0_RUN);
    if (!enc_probe_wait(ENC_PROBE_CTRL0, IMX23_SSP_CTRL0_RUN,
                        IMX23_SSP_CTRL0_RUN)) {
      goto fail;
    }
    if (!read) {
      IMX23_REG(ENC_PROBE_DATA) = tx[i];
    }
    IMX23_REG_SET(ENC_PROBE_CTRL0, IMX23_SSP_CTRL0_DATA_XFER);
    if (read) {
      if (!enc_probe_wait(ENC_PROBE_STATUS, IMX23_SSP_STATUS_FIFO_EMPTY, 0U)) {
        goto fail;
      }
      rx[i - txlen] = (uint8_t)IMX23_REG(ENC_PROBE_DATA);
    }
    if (!enc_probe_wait(ENC_PROBE_CTRL0, IMX23_SSP_CTRL0_RUN, 0U)) {
      goto fail;
    }
  }
  return true;

fail:
  IMX23_REG_CLR(ENC_PROBE_CTRL0, ENC_PROBE_LOCK_CS);
  IMX23_REG_SET(ENC_PROBE_CTRL0, IMX23_SSP_CTRL0_IGNORE_CRC);
  return false;
}

static bool enc_probe_bank(uint8_t bank) {
  const uint8_t clear[] = { 0xBFU, 0x03U };
  const uint8_t set[] = { 0x9FU, bank };

  return enc_probe_transfer(clear, sizeof(clear), NULL, 0U) &&
         enc_probe_transfer(set, sizeof(set), NULL, 0U);
}

static bool enc_probe_write(uint8_t reg, uint8_t value) {
  const uint8_t cmd[] = { (uint8_t)(0x40U | reg), value };

  return enc_probe_transfer(cmd, sizeof(cmd), NULL, 0U);
}

static bool enc_probe_read_mii(uint8_t reg, uint8_t *value) {
  uint8_t rx[2];

  if (!enc_probe_transfer(&reg, 1U, rx, sizeof(rx))) {
    return false;
  }
  *value = rx[1];
  return true;
}

static bool enc_probe_phy_status(uint16_t *status) {
  uint8_t busy, low, high;
  unsigned i;

  if (!enc_probe_bank(2U) ||
      !enc_probe_write(0x14U, 0x11U) || /* MIREGADR = PHSTAT2 */
      !enc_probe_write(0x12U, 0x01U) || /* MICMD.MIIRD */
      !enc_probe_bank(3U)) {
    return false;
  }
  for (i = 0U; i < 100U; i++) {
    if (!enc_probe_read_mii(0x0AU, &busy)) { /* MISTAT */
      return false;
    }
    if ((busy & 1U) == 0U) {
      break;
    }
    chThdSleepMilliseconds(1);
  }
  if (!enc_probe_bank(2U) || !enc_probe_write(0x12U, 0U)) {
    return false;
  }
  if (i == 100U ||
      !enc_probe_read_mii(0x18U, &low) ||
      !enc_probe_read_mii(0x19U, &high)) {
    return false;
  }
  *status = (uint16_t)low | ((uint16_t)high << 8);
  return true;
}

static bool enc_probe_start(BaseSequentialStream *chp) {
  static const uint8_t pins[] = { 0U, 2U, 5U, 6U };
  static const uint8_t reset[] = { 0xFFU };
  static const uint8_t read_estat[] = { 0x1DU };
  static const uint8_t select_bank3[] = { 0x9FU, 0x03U };
  static const uint8_t read_revision[] = { 0x12U };
  uint8_t estat, revision;
  uint16_t phstat2;
  unsigned i;

  for (i = 0U; i < sizeof(pins); i++) {
    imx23_iomux_set_pad(2U, pins[i], 0U,
                        IMX23_DRIVE_3V3 | IMX23_DRIVE_8MA);
  }
  palSetPadMode(GPIOC, 3U, PAL_MODE_INPUT_PULLUP);
  IMX23_REG_SET(IMX23_CLKCTRL_CLKSEQ, IMX23_CLKCTRL_CLKSEQ_BYPASS_SSP0);
  IMX23_REG(IMX23_CLKCTRL_SSP0) =
      (IMX23_REG(IMX23_CLKCTRL_SSP0) &
       ~(IMX23_CLKCTRL_SSP_CLKGATE | IMX23_CLKCTRL_SSP_DIV_MASK)) | 1U;
  IMX23_REG_CLR(ENC_PROBE_CTRL0, IMX23_SSP_CTRL0_SFTRST);
  if (!enc_probe_wait(ENC_PROBE_CTRL0, IMX23_SSP_CTRL0_SFTRST, 0U)) {
    chprintf(chp, "SSP0 reset release timed out\r\n");
    return false;
  }
  IMX23_REG_CLR(ENC_PROBE_CTRL0, IMX23_SSP_CTRL0_CLKGATE);
  IMX23_REG_SET(ENC_PROBE_CTRL0, IMX23_SSP_CTRL0_SFTRST);
  if (!enc_probe_wait(ENC_PROBE_CTRL0, IMX23_SSP_CTRL0_CLKGATE,
                      IMX23_SSP_CTRL0_CLKGATE)) {
    chprintf(chp, "SSP0 reset timed out\r\n");
    return false;
  }
  IMX23_REG_CLR(ENC_PROBE_CTRL0, IMX23_SSP_CTRL0_SFTRST);
  if (!enc_probe_wait(ENC_PROBE_CTRL0, IMX23_SSP_CTRL0_SFTRST, 0U)) {
    chprintf(chp, "SSP0 reset release timed out\r\n");
    return false;
  }
  IMX23_REG_CLR(ENC_PROBE_CTRL0, IMX23_SSP_CTRL0_CLKGATE);
  IMX23_REG(ENC_PROBE_TIMING) = IMX23_SSP_TIMING_TIMEOUT_MASK | (4U << 8);
  IMX23_REG(ENC_PROBE_CTRL1) = IMX23_SSP_CTRL1_WORD_LENGTH_8;
  IMX23_REG(ENC_PROBE_CTRL0) = 0U;

  if (!enc_probe_transfer(reset, sizeof(reset), NULL, 0U)) {
    chprintf(chp, "ENC28J60 reset SPI transfer timed out\r\n");
    return false;
  }
  chThdSleepMilliseconds(10);
  if (!enc_probe_transfer(read_estat, sizeof(read_estat), &estat, 1U) ||
      !enc_probe_transfer(select_bank3, sizeof(select_bank3), NULL, 0U) ||
      !enc_probe_transfer(read_revision, sizeof(read_revision), &revision, 1U)) {
    chprintf(chp, "ENC28J60 register SPI transfer timed out\r\n");
    return false;
  }
  chprintf(chp, "ENC28J60 SSP0 6 MHz: ESTAT=0x%02x EREVID=0x%02x %s\r\n",
           (unsigned)estat, (unsigned)revision,
           ((estat & 1U) != 0U && revision != 0U && revision != 0xFFU) ?
           "responding" : "no valid response");
  if ((estat & 1U) == 0U || revision == 0U || revision == 0xFFU) {
    return false;
  }
  chThdSleepMilliseconds(1000);
  if (!enc_probe_phy_status(&phstat2)) {
    chprintf(chp, "ENC28J60 PHY read failed or timed out\r\n");
    return false;
  }
  chprintf(chp, "PHSTAT2=0x%04x link: %s\r\n",
           (unsigned)phstat2, (phstat2 & 0x0400U) ? "UP" : "DOWN");
  return (phstat2 & 0x0400U) != 0U;
}

void imx23_enc_cmd_probe(BaseSequentialStream *chp, int argc, char *argv[]) {
  (void)argv;
  if (argc != 0) {
    chprintf(chp, "usage: encprobe\r\n");
    return;
  }
  if (encnet_started || encnet_reset_required) {
    chprintf(chp, "Ethernet is active or stalled; reset before probing\r\n");
    return;
  }
  (void)enc_probe_start(chp);
}

static bool enc_probe_write16(uint8_t reg, uint16_t value) {
  return enc_probe_write(reg, (uint8_t)value) &&
         enc_probe_write((uint8_t)(reg + 1U), (uint8_t)(value >> 8));
}

static bool enc_probe_read(uint8_t reg, uint8_t *value) {
  return enc_probe_transfer(&reg, 1U, value, 1U);
}

static bool enc_probe_bits(uint8_t op, uint8_t reg, uint8_t bits) {
  const uint8_t cmd[] = { (uint8_t)(op | reg), bits };

  return enc_probe_transfer(cmd, sizeof(cmd), NULL, 0U);
}

static bool enc_setup_mac(void) {
  static const uint8_t mac_regs[] = { 4U, 5U, 2U, 3U, 0U, 1U };
  unsigned i;

  if (!enc_probe_bank(0U) ||
      !enc_probe_write(0x1EU, 0x88U) ||
      !enc_probe_write16(0x08U, 0x0000U) ||
      !enc_probe_write16(0x0AU, 0x19FFU) ||
      !enc_probe_write16(0x0CU, 0x19FFU) ||
      !enc_probe_write16(0x00U, 0x0000U) ||
      !enc_probe_write16(0x04U, 0x1A00U) ||
      !enc_probe_bank(1U) || !enc_probe_write(0x18U, 0xA1U) ||
      !enc_probe_bank(2U) ||
      !enc_probe_write(0x00U, 0x0DU) ||
      !enc_probe_write(0x02U, 0x32U) ||
      !enc_probe_write(0x03U, 0x40U) ||
      !enc_probe_write(0x06U, 0x12U) ||
      !enc_probe_write(0x04U, 0x12U) ||
      !enc_probe_write16(0x0AU, 1518U) ||
      !enc_probe_bank(3U)) {
    return false;
  }
  for (i = 0U; i < sizeof(encnet_mac); i++) {
    if (!enc_probe_write(mac_regs[i], encnet_mac[i])) {
      return false;
    }
  }
  return enc_probe_bits(0x80U, 0x1FU, 0x04U);
}

void imx23_enc_cmd_arp_probe(BaseSequentialStream *chp, int argc, char *argv[]) {
  imx23_settings_t s;
  uint8_t target_ip[4], local_ip[4];
  char target_text[IP4ADDR_STRLEN_MAX], local_text[IP4ADDR_STRLEN_MAX];
  uint8_t tx[] = {
    0x7AU, 0U,                                  /* buffer write and control */
    0xFFU, 0xFFU, 0xFFU, 0xFFU, 0xFFU, 0xFFU, /* destination */
    0U, 0U, 0U, 0U, 0U, 0U,                  /* source */
    0x08U, 0x06U,                               /* ARP */
    0x00U, 0x01U, 0x08U, 0x00U, 0x06U, 0x04U, 0x00U, 0x01U,
    0U, 0U, 0U, 0U, 0U, 0U,
    0U, 0U, 0U, 0U,
    0U, 0U, 0U, 0U, 0U, 0U,
    0U, 0U, 0U, 0U
  };
  const uint8_t read_buffer = 0x3AU;
  uint8_t count, econ1, estat, header[6], frame[42];
  uint16_t next = 0U;
  systime_t start;

  (void)argv;
  if (argc != 0) {
    chprintf(chp, "usage: encarp\r\n");
    return;
  }
  if (encnet_started || encnet_reset_required) {
    chprintf(chp, "Ethernet is active or stalled; reset before raw ARP\r\n");
    return;
  }
  imx23_settings_snapshot(&s);
  memcpy(encnet_mac, s.mac, sizeof(encnet_mac));
  memcpy(local_ip, &s.ip.addr, sizeof(local_ip));
  memcpy(target_ip, &s.tftp_server.addr, sizeof(target_ip));
  memcpy(&tx[8], encnet_mac, sizeof(encnet_mac));
  memcpy(&tx[24], encnet_mac, sizeof(encnet_mac));
  memcpy(&tx[30], local_ip, sizeof(local_ip));
  memcpy(&tx[40], target_ip, sizeof(target_ip));
  ip4addr_ntoa_r(&s.ip, local_text, sizeof(local_text));
  ip4addr_ntoa_r(&s.tftp_server, target_text, sizeof(target_text));
  if (!enc_probe_start(chp)) {
    chprintf(chp, "ARP test requires a responding controller and link\r\n");
    return;
  }

  if (!enc_setup_mac()) {
    chprintf(chp, "ENC28J60 MAC setup SPI failure\r\n");
    return;
  }
  if (!enc_probe_bank(0U) ||
      !enc_probe_write16(0x02U, 0x1A00U) ||
      !enc_probe_write16(0x06U, 0x1A00U + sizeof(tx) - 2U) ||
      !enc_probe_bits(0xA0U, 0x1CU, 0x0AU) ||
      !enc_probe_transfer(tx, sizeof(tx), NULL, 0U) ||
      !enc_probe_bits(0x80U, 0x1FU, 0x08U)) {
    chprintf(chp, "ENC28J60 transmit setup SPI failure\r\n");
    return;
  }
  start = chVTGetSystemTimeX();
  do {
    if (!enc_probe_read(0x1FU, &econ1)) {
      chprintf(chp, "ENC28J60 transmit status SPI failure\r\n");
      return;
    }
    if ((econ1 & 0x08U) == 0U) {
      break;
    }
    chThdSleepMilliseconds(1);
  } while (chVTTimeElapsedSinceX(start) < TIME_MS2I(1000U));
  if ((econ1 & 0x08U) != 0U) {
    chprintf(chp, "ENC28J60 transmit timed out\r\n");
    return;
  }
  if (!enc_probe_read(0x1DU, &estat) || (estat & 0x02U) != 0U) {
    chprintf(chp, "ENC28J60 transmit failed (status read or TXABRT)\r\n");
    return;
  }
  chprintf(chp, "ARP request sent: %s -> %s\r\n", local_text, target_text);

  start = chVTGetSystemTimeX();
  while (chVTTimeElapsedSinceX(start) < TIME_MS2I(5000U)) {
    uint16_t length, status, following;
    bool match;

    if (!enc_probe_bank(1U) || !enc_probe_read(0x19U, &count)) {
      chprintf(chp, "ENC28J60 receive count SPI failure\r\n");
      return;
    }
    if (count == 0U) {
      chThdSleepMilliseconds(10);
      continue;
    }
    if (!enc_probe_bank(0U) || !enc_probe_write16(0x00U, next) ||
        !enc_probe_transfer(&read_buffer, 1U, header, sizeof(header))) {
      chprintf(chp, "ENC28J60 receive header SPI failure\r\n");
      return;
    }
    following = (uint16_t)header[0] | ((uint16_t)header[1] << 8);
    length = (uint16_t)header[2] | ((uint16_t)header[3] << 8);
    status = (uint16_t)header[4] | ((uint16_t)header[5] << 8);
    if (following > 0x19FFU || length > 1518U) {
      chprintf(chp, "ENC28J60 invalid RX header: next=0x%04x length=%u\r\n",
               (unsigned)following, (unsigned)length);
      return;
    }
    match = false;
    if ((status & 0x80U) != 0U && length >= sizeof(frame) + 4U) {
      if (!enc_probe_transfer(&read_buffer, 1U, frame, sizeof(frame))) {
        chprintf(chp, "ENC28J60 receive data SPI failure\r\n");
        return;
      }
      match = memcmp(frame, encnet_mac, sizeof(encnet_mac)) == 0 &&
              frame[12] == 0x08U && frame[13] == 0x06U &&
              frame[14] == 0U && frame[15] == 1U &&
              frame[16] == 0x08U && frame[17] == 0U &&
              frame[18] == 6U && frame[19] == 4U &&
              frame[20] == 0U && frame[21] == 2U &&
              memcmp(&frame[28], target_ip, sizeof(target_ip)) == 0 &&
              memcmp(&frame[32], encnet_mac, sizeof(encnet_mac)) == 0 &&
              memcmp(&frame[38], local_ip, sizeof(local_ip)) == 0;
    }
    if (!enc_probe_write16(0x0CU, following != 0U ? following - 1U : 0x19FFU) ||
        !enc_probe_bits(0x80U, 0x1EU, 0x40U)) {
      chprintf(chp, "ENC28J60 receive release SPI failure\r\n");
      return;
    }
    next = following;
    if (match) {
      chprintf(chp, "ARP reply received from %s: "
               "%02x:%02x:%02x:%02x:%02x:%02x\r\n",
               target_text,
               (unsigned)frame[22], (unsigned)frame[23], (unsigned)frame[24],
               (unsigned)frame[25], (unsigned)frame[26], (unsigned)frame[27]);
      return;
    }
  }
  chprintf(chp, "ARP reply timed out\r\n");
}

static struct netif encnet_if;
static mutex_t encnet_mutex;
static semaphore_t encnet_add_done;
static unsigned encnet_add_stage;
static bool encnet_add_ok;
static uint16_t encnet_rx_next;
static uint8_t encnet_tx[1516U];
static uint8_t encnet_rx[1518U];
static THD_WORKING_AREA(encnet_wa, 4096U);

static err_t encnet_output(struct netif *netif, struct pbuf *p) {
  uint8_t econ1, estat;
  systime_t start;
  bool ok;

  (void)netif;
  if (p->tot_len < 14U || p->tot_len > sizeof(encnet_tx) - 2U) {
    return ERR_BUF;
  }
  chMtxLock(&encnet_mutex);
  encnet_tx[0] = 0x7AU;
  encnet_tx[1] = 0U;
  if (pbuf_copy_partial(p, &encnet_tx[2], p->tot_len, 0U) != p->tot_len) {
    chMtxUnlock(&encnet_mutex);
    return ERR_BUF;
  }
  ok = enc_probe_bank(0U) &&
       enc_probe_write16(0x02U, 0x1A00U) &&
       enc_probe_write16(0x06U, 0x1A00U + p->tot_len) &&
       enc_probe_bits(0xA0U, 0x1CU, 0x0AU) &&
       enc_probe_transfer(encnet_tx, p->tot_len + 2U, NULL, 0U) &&
       enc_probe_bits(0x80U, 0x1FU, 0x08U);
  start = chVTGetSystemTimeX();
  while (ok) {
    ok = enc_probe_read(0x1FU, &econ1);
    if (!ok || (econ1 & 0x08U) == 0U) {
      break;
    }
    if (chVTTimeElapsedSinceX(start) >= TIME_MS2I(1000U)) {
      ok = false;
      break;
    }
    chThdSleepMilliseconds(1);
  }
  if (ok) {
    ok = enc_probe_read(0x1DU, &estat) && (estat & 0x02U) == 0U;
  }
  chMtxUnlock(&encnet_mutex);
  return ok ? ERR_OK : ERR_IF;
}

static err_t encnet_init(struct netif *netif) {
  chSysLock();
  encnet_add_stage = 2U;
  chSysUnlock();
  netif->name[0] = 'e';
  netif->name[1] = 'n';
  netif->hwaddr_len = sizeof(encnet_mac);
  memcpy(netif->hwaddr, encnet_mac, sizeof(encnet_mac));
  netif->mtu = 1500U;
  netif->flags = NETIF_FLAG_BROADCAST | NETIF_FLAG_ETHARP | NETIF_FLAG_ETHERNET;
  netif->output = etharp_output;
  netif->linkoutput = encnet_output;
  return ERR_OK;
}

static bool encnet_read_rx(uint16_t offset, uint8_t *buf, uint16_t length) {
  const uint8_t read_buffer = 0x3AU;
  uint16_t first = length;

  if ((uint32_t)offset + first > 0x1A00U) {
    first = (uint16_t)(0x1A00U - offset);
  }
  if (!enc_probe_write16(0x00U, offset) ||
      !enc_probe_transfer(&read_buffer, 1U, buf, first)) {
    return false;
  }
  if (first < length) {
    return enc_probe_write16(0x00U, 0U) &&
           enc_probe_transfer(&read_buffer, 1U, buf + first, length - first);
  }
  return true;
}

/* Returns 1 for a packet, 0 for no packet, -1 for an SPI or RX error. */
static int encnet_receive(uint16_t *length) {
  uint8_t count, hdr[6];
  uint16_t next, size, status;

  if (!enc_probe_bank(1U) || !enc_probe_read(0x19U, &count)) {
    return -1;
  }
  if (count == 0U) {
    return 0;
  }
  if (!enc_probe_bank(0U) ||
      !encnet_read_rx(encnet_rx_next, hdr, sizeof(hdr))) {
    return -1;
  }
  next = (uint16_t)hdr[0] | ((uint16_t)hdr[1] << 8);
  size = (uint16_t)hdr[2] | ((uint16_t)hdr[3] << 8);
  status = (uint16_t)hdr[4] | ((uint16_t)hdr[5] << 8);
  if (next > 0x19FFU || size > sizeof(encnet_rx) || size < 4U) {
    return -1;
  }
  if ((status & 0x80U) != 0U && size > 4U &&
      !encnet_read_rx((encnet_rx_next + sizeof(hdr)) % 0x1A00U,
                      encnet_rx, size - 4U)) {
    return -1;
  }
  if (!enc_probe_write16(0x0CU, next != 0U ? next - 1U : 0x19FFU) ||
      !enc_probe_bits(0x80U, 0x1EU, 0x40U)) {
    return -1;
  }
  encnet_rx_next = next;
  *length = (status & 0x80U) != 0U ? size - 4U : 0U;
  return 1;
}

static THD_FUNCTION(encnet_thread, arg) {
  systime_t last_link = chVTGetSystemTimeX();
  bool link_up = true;

  (void)arg;
  chRegSetThreadName("encnet");
  while (true) {
    uint16_t length = 0U;
    int result;

    chMtxLock(&encnet_mutex);
    result = encnet_receive(&length);
    chMtxUnlock(&encnet_mutex);
    if (result < 0) {
      cli_syslog_printf(3U, "ENC28J60 receive failed; link disabled");
      (void)netifapi_netif_set_link_down(&encnet_if);
      return;
    }
    if (result > 0 && length >= 14U) {
      struct pbuf *p = pbuf_alloc(PBUF_RAW, length, PBUF_POOL);

      if (p == NULL) {
        cli_syslog_printf(3U, "ENC28J60 receive: pbuf allocation failed");
      }
      else if (pbuf_take(p, encnet_rx, length) != ERR_OK ||
               encnet_if.input(p, &encnet_if) != ERR_OK) {
        pbuf_free(p);
        cli_syslog_printf(3U, "ENC28J60 receive: lwIP input failed");
      }
    }
    if (chVTTimeElapsedSinceX(last_link) >= TIME_MS2I(1000U)) {
      uint16_t status;
      bool ok;

      chMtxLock(&encnet_mutex);
      ok = enc_probe_phy_status(&status);
      chMtxUnlock(&encnet_mutex);
      if (!ok) {
        cli_syslog_printf(3U, "ENC28J60 PHY read failed; link disabled");
        (void)netifapi_netif_set_link_down(&encnet_if);
        return;
      }
      if (((status & 0x0400U) != 0U) != link_up) {
        err_t err;
        link_up = (status & 0x0400U) != 0U;
        err = link_up ? netifapi_netif_set_link_up(&encnet_if) :
                        netifapi_netif_set_link_down(&encnet_if);
        if (err != ERR_OK) {
          cli_syslog_printf(3U, "ENC28J60 link update failed: %d", (int)err);
          return;
        }
      }
      last_link = chVTGetSystemTimeX();
    }
    if (result == 0) {
      chThdSleepMilliseconds(10);
    }
  }
}

static void encnet_add_cb(void *arg) {
  (void)arg;
  chSysLock();
  encnet_add_stage = 1U;
  chSysUnlock();
  encnet_add_ok = netif_add(&encnet_if, &encnet_settings.ip,
                            &encnet_settings.netmask, &encnet_settings.gateway, NULL,
                            encnet_init, tcpip_input) != NULL;
  chSemSignal(&encnet_add_done);
}

void imx23_enc_cmd_start(BaseSequentialStream *chp, int argc, char *argv[]) {
  err_t err;
  char ip_text[IP4ADDR_STRLEN_MAX];

  (void)argv;
  if (argc != 0) {
    chprintf(chp, "usage: encnet\r\n");
    return;
  }
  if (encnet_started) {
    chprintf(chp, "Ethernet already started\r\n");
    return;
  }
  if (encnet_reset_required) {
    chprintf(chp, "lwIP startup previously timed out; reset required\r\n");
    return;
  }
  imx23_settings_snapshot(&encnet_settings);
  memcpy(encnet_mac, encnet_settings.mac, sizeof(encnet_mac));
  if (!enc_probe_start(chp) || !enc_setup_mac()) {
    chprintf(chp, "Ethernet initialization failed\r\n");
    return;
  }
  chMtxObjectInit(&encnet_mutex);
  encnet_rx_next = 0U;
  chprintf(chp, "Starting lwIP TCP/IP thread...\r\n");
  if (!imx23_lwip_start()) {
    chprintf(chp, "lwIP TCP/IP thread startup failed or timed out; reset required\r\n");
    return;
  }
  chprintf(chp, "Adding Ethernet interface...\r\n");
  encnet_add_stage = 0U;
  chSemObjectInit(&encnet_add_done, 0);
  err = tcpip_try_callback(encnet_add_cb, NULL);
  if (err != ERR_OK) {
    chprintf(chp, "Ethernet netif callback post failed: %d\r\n", (int)err);
    return;
  }
  if (chSemWaitTimeout(&encnet_add_done, TIME_MS2I(5000U)) != MSG_OK) {
    unsigned stage;

    chSysLock();
    stage = encnet_add_stage;
    chSysUnlock();
    encnet_reset_required = true;
    chprintf(chp, "Ethernet netif add timed out (stage %u); reset required\r\n",
             stage);
    return;
  }
  if (!encnet_add_ok) {
    chprintf(chp, "Ethernet netif add failed\r\n");
    return;
  }
  chprintf(chp, "Enabling Ethernet interface...\r\n");
#if defined(BOARD_IMX23_EVK)
  err = netifapi_netif_set_up(&encnet_if);
  if (err == ERR_OK) err = netifapi_netif_set_link_up(&encnet_if);
  if (err == ERR_OK)
    err = netifapi_netif_common(&encnet_if, imx23_lwip_register_enc_route,
                                NULL);
#else
  err = netifapi_netif_set_default(&encnet_if);
  if (err == ERR_OK) err = netifapi_netif_set_up(&encnet_if);
  if (err == ERR_OK) err = netifapi_netif_set_link_up(&encnet_if);
#endif
  if (err != ERR_OK) {
    chprintf(chp, "Ethernet netif setup failed: %d\r\n", (int)err);
    if (netifapi_netif_remove(&encnet_if) != ERR_OK) {
      chprintf(chp, "Ethernet netif removal failed; reset required\r\n");
      encnet_started = true;
    }
    return;
  }
  encnet_started = true;
  chThdCreateStatic(encnet_wa, sizeof(encnet_wa), NORMALPRIO,
                    encnet_thread, NULL);
  cli_syslog_network_ready();
  chprintf(chp, "Ethernet started: %s\r\n",
           ip4addr_ntoa_r(&encnet_settings.ip, ip_text, sizeof(ip_text)));
}

static bool network_cli_ready(BaseSequentialStream *chp) {
  if (!imx23_lwip_started()) {
    chprintf(chp, "start usbnet or encnet first\r\n");
    return false;
  }
  return true;
}

void imx23_enc_cmd_ifconfig(BaseSequentialStream *chp, int argc, char *argv[]) {
  if (network_cli_ready(chp)) net_shell_cmd_ifconfig(chp, argc, argv);
}

void imx23_enc_cmd_arp(BaseSequentialStream *chp, int argc, char *argv[]) {
  if (network_cli_ready(chp)) net_shell_cmd_arp(chp, argc, argv);
}

void imx23_enc_cmd_ping(BaseSequentialStream *chp, int argc, char *argv[]) {
  if (network_cli_ready(chp)) net_shell_cmd_ping(chp, argc, argv);
}

void imx23_enc_cmd_tftp(BaseSequentialStream *chp, int argc, char *argv[]) {
  if (network_cli_ready(chp)) ramfs_cmd_tftp(chp, argc, argv);
}
#endif
