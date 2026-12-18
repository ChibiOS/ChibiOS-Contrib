/*
 * SPDX-License-Identifier: Apache-2.0
 * NUC126 PDMA software requests, basic mode.
 */
#ifndef NUC126_PDMA_H
#define NUC126_PDMA_H

#include "hal.h"

#define NUC126_PDMA_CHANNELS 5U

/* The caller owns the shared IRQ, enables the PDMA clock and serializes
   channel configuration. Only reset a channel after stopping its producer. */
static inline void nuc126PdmaStop(unsigned ch) {
  osalDbgCheck(ch < NUC126_PDMA_CHANNELS);
  PDMA->INTEN &= ~(1U << ch);
  PDMA->RESET = 1U << ch;
}

static inline void nuc126PdmaEnable(unsigned ch) {
  osalDbgCheck(ch < NUC126_PDMA_CHANNELS);
  uint32_t mask = 1U << ch;

  if (ch < 4U) {
    PDMA->REQSEL0_3 &= ~(0xffU << (8U * ch));
  } else {
    PDMA->REQSEL4 = 0U;
  }
  PDMA->ABTSTS = mask;
  PDMA->TDSTS = mask;
  PDMA->CHCTL |= mask;
  PDMA->INTEN |= mask;
}

/* Source must stay valid through completion. Byte transfers with a fixed
   peripheral address and four-beat bursts. Count is stored as N minus one. */
static inline bool nuc126PdmaSend(unsigned ch, const void *src,
                                 volatile void *dst, size_t count) {
  if (ch >= NUC126_PDMA_CHANNELS || count == 0U || count > 65536U ||
      (PDMA->CHCTL & (1U << ch)) == 0U ||
      ((PDMA->TRGSTS | PDMA->TACTSTS | PDMA->TDSTS | PDMA->ABTSTS) &
       (1U << ch)) != 0U) {
    return false;
  }
  PDMA->DSCT[ch].SA = (uintptr_t)src;
  PDMA->DSCT[ch].DA = (uintptr_t)dst;
  PDMA->DSCT[ch].CTL = ((count - 1U) << PDMA_DSCT_CTL_TXCNT_Pos) |
                       (3U << PDMA_DSCT_CTL_DAINC_Pos) |
                       (5U << PDMA_DSCT_CTL_BURSIZE_Pos) | 1U;
  __DMB();
  PDMA->SWREQ = 1U << ch;
  return true;
}

typedef enum {
  NUC126_PDMA_PENDING,
  NUC126_PDMA_COMPLETE,
  NUC126_PDMA_ABORTED
} nuc126_pdma_status_t;

/* Acknowledge only this channel. An abort takes precedence over completion. */
static inline nuc126_pdma_status_t nuc126PdmaStatus(unsigned ch) {
  osalDbgCheck(ch < NUC126_PDMA_CHANNELS);
  uint32_t mask = 1U << ch;
  uint32_t abort = PDMA->ABTSTS & mask;
  uint32_t done = PDMA->TDSTS & mask;

  if (abort != 0U) {
    PDMA->ABTSTS = mask;
  }
  if (done != 0U) {
    PDMA->TDSTS = mask;
  }
  return abort != 0U ? NUC126_PDMA_ABORTED :
         done != 0U ? NUC126_PDMA_COMPLETE : NUC126_PDMA_PENDING;
}

#endif /* NUC126_PDMA_H */
