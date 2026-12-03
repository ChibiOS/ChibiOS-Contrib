#define _GNU_SOURCE
#include <sys/mman.h>
#include "hal.h"
#include "../../../os/hal/ports/IMX23/IMX23xx/imx23_dma.c"

int main(void) {
  const unsigned ch = IMX23_DMA_CH_GPMI0;
  imx23_dma_ccw_t ccw;
  void *regs = mmap((void *)(uintptr_t)0x80000000U, 0x30000U,
                    PROT_READ | PROT_WRITE,
                    MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);

  assert(regs != MAP_FAILED);
  assert(ch == 4U);
  imx23_dma_start_chain(IMX23_DMA_APBH, ch, &ccw, 5U);
  assert(IMX23_REG(IMX23_DMA_CH_SEMA(IMX23_DMA_APBH, ch)) == 5U);
  assert(IMX23_REG(IMX23_APBH_CTRL0 + 8U) == (1U << 12));
  IMX23_REG(IMX23_DMA_CH_SEMA(IMX23_DMA_APBH, ch)) = 1U << 16;
  assert(!imx23_dma_done(IMX23_DMA_APBH, ch));
  IMX23_REG(IMX23_DMA_CH_SEMA(IMX23_DMA_APBH, ch)) = 1U;
  assert(imx23_dma_done(IMX23_DMA_APBH, ch));
  imx23_dma_irq_clear(IMX23_DMA_APBH, ch);
  assert(IMX23_REG(IMX23_APBH_CTRL1 + 8U) == (1U << ch));
  assert(IMX23_REG(IMX23_APBH_CTRL2 + 8U) == (1U << ch));
  imx23_dma_start(IMX23_DMA_APBX, IMX23_DMA_CH_AUDIO_DAC, &ccw);
  assert(IMX23_REG(IMX23_DMA_CH_SEMA(IMX23_DMA_APBX, IMX23_DMA_CH_AUDIO_DAC)) == 1U);
  assert(munmap(regs, 0x30000U) == 0);
  return 0;
}
