#define _GNU_SOURCE
#include <sys/mman.h>
#include "hal.h"
#include "../../../os/hal/ports/IMX23/IMX23xx/imx23_gpmi_nand.c"

static IMX23NANDDriver driver;
static imx23_dma_ccw_t captured[8];
static uint8_t command[8];
static unsigned captured_count;
static unsigned calls;
static bool erased_data;
static bool dma_stuck;
static uint8_t test_status;
static bool scrub_read;
static bool scrub_corrupt;
static bool fail_mark_status;
static systime_t test_time;
static uint8_t test_page[IMX23_NAND_MAX_PAGE_SIZE];

systime_t chVTGetSystemTimeX(void) {
  return test_time++;
}

void imx23_dma_reset(unsigned bus, unsigned ch) {
  (void)bus;
  (void)ch;
}

void imx23_dma_irq_clear(unsigned bus, unsigned ch) {
  (void)bus;
  (void)ch;
}

void imx23_dma_stop(unsigned bus, unsigned ch) {
  (void)bus;
  (void)ch;
}

bool imx23_dma_done(unsigned bus, unsigned ch) {
  (void)bus;
  (void)ch;
  return !dma_stuck;
}

void imx23_dma_start_chain(unsigned bus, unsigned ch, imx23_dma_ccw_t *ccw,
                           unsigned count) {
  (void)bus;
  (void)ch;
  if (calls++ == 0U) {
    captured_count = count;
    memcpy(captured, ccw, count * sizeof(*ccw));
    memcpy(command, driver.cmd_buf, sizeof(command));
    erased_data = true;
    for (unsigned i = 0U; i < driver.geo.page_size + driver.geo.oob_size; i++) {
      if (driver.data_buf[i] != 0xFFU) {
        erased_data = false;
        break;
      }
    }
  }
  else if (scrub_read && count == 5U &&
           driver.cmd_buf[0] == IMX23_NAND_CMD_READ0) {
    memset(driver.data_buf, 0xFF, driver.geo.page_size + driver.geo.oob_size);
    if (scrub_corrupt) {
      memset(driver.data_buf, 0, 3U);
    }
  }
  else {
    driver.data_buf[0] = fail_mark_status && calls == 5U ?
                         IMX23_NAND_STATUS_FAIL : test_status;
  }
}

static void reset_capture(void) {
  calls = 0U;
  captured_count = 0U;
}

int main(void) {
  const uint8_t id[8] = {0xECU, 0xDAU, 0x10U, 0x95U, 0x44U, 0U, 0U, 0U};
  nand_chip_geo_t separate, aliased;
  uint8_t address[5], oob[64];
  const uint8_t page_expected[] = {0U, 0U, 0x40U, 0x23U, 0x01U};
  const uint8_t erase_expected[] = {0x40U, 0x23U, 0x01U};
  const uint8_t oob_expected[] = {0x00U, 0x00U, 0x08U, 0x40U, 0x23U, 0x01U, 0x30U};
  const uint8_t write_expected[] = {0x80U, 0x00U, 0x00U, 0x40U, 0x23U, 0x01U, 0x10U};
  void *regs = mmap((void *)(uintptr_t)0x80000000U, 0x50000U,
                    PROT_READ | PROT_WRITE,
                    MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);

  assert(regs != MAP_FAILED);
  IMX23_REG(IMX23_CLKCTRL_GPMI) = IMX23_CLKCTRL_GPMI_CLKGATE |
                                  IMX23_CLKCTRL_GPMI_DIV_FRAC_EN | 17U;
  assert(gpmi_clock_setup());
  assert(IMX23_REG(IMX23_CLKCTRL_GPMI) == 1U);
  assert(IMX23_REG(IMX23_CLKCTRL_CLKSEQ + 4U) ==
         IMX23_CLKCTRL_CLKSEQ_BYPASS_GPMI);
  assert(IMX23_REG(IMX23_CLKCTRL_GPMI + 8U) == 0U);
  assert(wait_reg(IMX23_GPMI_CTRL0, IMX23_GPMI_CTRL0_SFTRST, false));
  assert(!wait_reg(IMX23_GPMI_CTRL0, IMX23_GPMI_CTRL0_CLKGATE, true));
  assert(!gpmi_reset_block(IMX23_GPMI_CTRL0, false));
  assert(gpmi_reset_block(IMX23_BCH_CTRL, true));
  assert(IMX23_REG(IMX23_BCH_CTRL + 4U) == 0U);
  assert(imx23_nand_scan(&driver) == IMX23_NAND_ERR_NOT_READY);

  assert(nand_chip_decode(id, &separate) == NAND_CHIP_OK);
  memcpy(aliased.id, id, sizeof(id));
  assert(nand_chip_decode(aliased.id, &aliased) == NAND_CHIP_OK);
  assert(memcmp(&separate, &aliased, sizeof(separate)) == 0);
  assert(memcmp(aliased.id, id, sizeof(id)) == 0);

  driver.geo = separate;
  driver.geo.blocks = 1U;
  driver.probed = true;
  driver.ready = true;
  dma_stuck = true;
  assert(imx23_nand_scan(&driver) == IMX23_NAND_ERR_IO);
  assert(!driver.ready);
  dma_stuck = false;
  driver.geo = separate;
  driver.ready = true;
  assert(nand_page_addr(&driver, 0x12340U, address) == 5U);
  assert(memcmp(address, page_expected, sizeof(page_expected)) == 0);
  assert(nand_row_addr(&driver, 0x48DU, address) == 3U);
  assert(memcmp(address, erase_expected, sizeof(erase_expected)) == 0);

  reset_capture();
  assert(imx23_nand_read_oob_raw(&driver, 0x12340U, oob) == IMX23_NAND_OK);
  assert(captured_count == 5U);
  assert(memcmp(command, oob_expected, sizeof(oob_expected)) == 0);
  assert((captured[2].pio[0] & (3U << 24)) == IMX23_GPMI_CTRL0_CMD_MODE_WAITRDY);
  assert((captured[3].pio[0] & (3U << 24)) == IMX23_GPMI_CTRL0_CMD_MODE_READ);

  reset_capture();
  assert(imx23_nand_read_page_raw(&driver, 0x12340U, NULL, NULL) == IMX23_NAND_OK);
  assert((captured[2].pio[0] & (3U << 24)) == IMX23_GPMI_CTRL0_CMD_MODE_WAITRDY);
  assert((captured[3].pio[0] & (3U << 24)) == IMX23_GPMI_CTRL0_CMD_MODE_READ);

  memset(driver.data_buf, 0U, sizeof(driver.data_buf));
  reset_capture();
  assert(imx23_nand_write_page_raw(&driver, 0x12340U, NULL, NULL) == IMX23_NAND_OK);
  assert(memcmp(command, write_expected, sizeof(write_expected)) == 0);
  assert(erased_data);

  driver.bbt.array = driver.bbt_array;
  driver.bbt.len = (driver.geo.blocks + 31U) / 32U;
  bitmapObjectInit(&driver.bbt, 0U);
  assert(imx23_nand_mark_bad(&driver, driver.geo.blocks) == IMX23_NAND_ERR_PARAM);

  test_status = IMX23_NAND_STATUS_FAIL;
  reset_capture();
  assert(imx23_nand_mark_bad(&driver, 0U) == IMX23_NAND_ERR_PROG);
  assert(imx23_nand_is_bad(&driver, 0U));

  test_status = 0U;
  reset_capture();
  assert(imx23_nand_scrub_block(&driver, 0U, false) == IMX23_NAND_OK);
  assert(calls == 2U);
  assert(!imx23_nand_is_bad(&driver, 0U));

  driver.geo.pages_per_block = 2U;
  scrub_read = true;
  reset_capture();
  assert(imx23_nand_scrub_block(&driver, 0U, true) == IMX23_NAND_OK);
  assert(calls == 4U);

  scrub_corrupt = true;
  fail_mark_status = true;
  reset_capture();
  assert(imx23_nand_scrub_block(&driver, 0U, true) == IMX23_NAND_ERR_PROG);
  assert(imx23_nand_is_bad(&driver, 0U));
  fail_mark_status = false;
  scrub_corrupt = false;
  scrub_read = false;

  dma_stuck = true;
  assert(imx23_nand_scrub_block(&driver, 0U, true) == IMX23_NAND_ERR_IO);
  assert(imx23_nand_is_bad(&driver, 0U));
  dma_stuck = false;

  /* Physical block addressing must not change when the logical map changes. */
  driver.geo = separate;
  driver.geo.good_blocks = 2U;
  driver.l2p[0] = 4U;
  driver.l2p[1] = 7U;
  IMX23_REG(IMX23_BCH_CTRL) = IMX23_BCH_CTRL_COMPLETE_IRQ;
  IMX23_REG(IMX23_BCH_STATUS0) = 0U;
  memset(driver.aux_buf, 0, sizeof(driver.aux_buf));
  memset(driver.data_buf, 0xa5, sizeof(driver.data_buf));
  reset_capture();
  assert(imx23_nand_pread(&driver, 7U, driver.geo.page_size * 2U + 3U,
                           test_page, 5U) == IMX23_NAND_OK);
  assert(nand_page_addr(&driver, 7U * driver.geo.pages_per_block + 2U,
                        address) == 5U);
  assert(command[0] == IMX23_NAND_CMD_READ0);
  assert(memcmp(&command[1], address, 5U) == 0);
  assert(test_page[0] == 0xa5U && test_page[4] == 0xa5U);

  driver.l2p[1] = 8U;
  reset_capture();
  assert(imx23_nand_pread(&driver, 7U, 0U, test_page, 1U) == IMX23_NAND_OK);
  assert(nand_page_addr(&driver, 7U * driver.geo.pages_per_block, address) == 5U);
  assert(memcmp(&command[1], address, 5U) == 0);
  reset_capture();
  assert(imx23_nand_lread(&driver, 1U, 0U, test_page, 1U) == IMX23_NAND_OK);
  assert(nand_page_addr(&driver, 8U * driver.geo.pages_per_block, address) == 5U);
  assert(memcmp(&command[1], address, 5U) == 0);

  reset_capture();
  assert(imx23_nand_pread(&driver, 7U, driver.geo.block_size, NULL, 0U) ==
         IMX23_NAND_OK);
  assert(calls == 0U);
  assert(imx23_nand_pread(&driver, 7U, UINT32_MAX, test_page, 2U) ==
         IMX23_NAND_ERR_PARAM);
  assert(imx23_nand_pread(&driver, driver.geo.blocks, 0U, test_page, 1U) ==
         IMX23_NAND_ERR_PARAM);
  assert(imx23_nand_pread(&driver, 7U, 0U, NULL, 1U) ==
         IMX23_NAND_ERR_PARAM);
  assert(imx23_nand_pwrite_page(&driver, 7U, driver.geo.pages_per_block,
                                 test_page) == IMX23_NAND_ERR_PARAM);
  assert(imx23_nand_pwrite_page(&driver, driver.geo.blocks, 0U, test_page) ==
         IMX23_NAND_ERR_PARAM);
  reset_capture();
  memset(test_page, 0x5a, sizeof(test_page));
  assert(imx23_nand_pwrite_page(&driver, 7U, 2U, test_page) == IMX23_NAND_OK);
  assert(nand_page_addr(&driver, 7U * driver.geo.pages_per_block + 2U,
                        address) == 5U);
  assert(command[0] == IMX23_NAND_CMD_SEQIN);
  assert(memcmp(&command[1], address, 5U) == 0);

  driver.ready = false;
  assert(imx23_nand_pread(&driver, 7U, 0U, test_page, 1U) ==
         IMX23_NAND_ERR_PARAM);
  assert(imx23_nand_pwrite_page(&driver, 7U, 0U, test_page) ==
         IMX23_NAND_ERR_PARAM);
  assert(imx23_nand_read_oob_raw(&driver, 0U, oob) == IMX23_NAND_ERR_NOT_READY);
  driver.geo.row_bytes = 2U;
  assert(nand_page_addr(&driver, 0x1234U, address) == 4U);
  assert(address[2] == 0x34U && address[3] == 0x12U);
  assert(munmap(regs, 0x50000U) == 0);
  return 0;
}
