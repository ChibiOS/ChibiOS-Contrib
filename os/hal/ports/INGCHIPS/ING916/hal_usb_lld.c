/*
    ChibiOS - Copyright (C) 2006-2026 Giovanni Di Sirio.
    ING916 driver - Copyright (C) 2026 Ricardo Arcos.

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
 * @file    ING916/hal_usb_lld.c
 * @brief   ING916 USB subsystem low level driver code.
 * @details How the driver uses the core (all of it in buffer DMA mode):
 *
 *          - IN transfers: each packet is copied into the endpoint's bounce
 *            buffer and sent as a one-packet DMA transfer. The next packet
 *            goes out from the transfer complete interrupt.
 *          - OUT transfers: the endpoint is armed for one max-size packet
 *            into its bounce buffer; on completion the data is copied out
 *            and the endpoint re-armed until a short packet arrives or the
 *            requested size is reached.
 *          - EP0 OUT is kept armed at all times, with SETUP count 3 and its
 *            bounce buffer as DMA target, so SETUP packets always land
 *            somewhere. While no OUT transfer is requested it stays NAKed
 *            for data (SETUP packets are accepted regardless of NAK). The
 *            SETUP packet is read from the start of the buffer, as the
 *            INGCHIPS SDK driver does.
 *
 *          Register sequences for core setup, FIFO layout and flushing come
 *          from the INGCHIPS SDK driver (peripheral_usb.c), which is what
 *          the stock keyboard firmware runs; the request handling structure
 *          comes from the ChibiOS OTGv1 driver.
 *
 *          Every busy wait is bounded: a hang with interrupts masked is the
 *          one failure this port cannot report on a keyboard without a
 *          debug output.
 *
 * @addtogroup USB
 * @{
 */

#include <string.h>

#include "hal.h"

#if (HAL_USE_USB == TRUE) || defined(__DOXYGEN__)

#include "peripheral_sysctrl.h"
#include "peripheral_pinctrl.h"

/* Debug trace of the first USB events after start (ING916_USB_TRACE):
   resets, enumeration done, SETUP packets, IN starts, EP0 OUT completions
   and stalls with their caller. Kept out of normal builds.*/
#if defined(ING916_USB_TRACE) && (ING916_USB_TRACE == TRUE)
#define USB_TRACE_SIZE              128U
ing916_usb_trace_t ing916_usb_trace[USB_TRACE_SIZE];
volatile uint32_t ing916_usb_trace_count;

static void usb_trace(uint8_t ev, const void *data, uint8_t len) {
  uint32_t n = ing916_usb_trace_count;

  if (n >= USB_TRACE_SIZE) {
    return;
  }
  ing916_usb_trace[n].cycles = DWT->CYCCNT;
  ing916_usb_trace[n].ms     = (uint16_t)osalOsGetSystemTimeX();
  ing916_usb_trace[n].ev     = ev;
  ing916_usb_trace[n].len    = len;
  memset(ing916_usb_trace[n].data, 0, sizeof(ing916_usb_trace[n].data));
  memcpy(ing916_usb_trace[n].data, data, len > 8U ? 8U : len);
  ing916_usb_trace_count = n + 1U;
}

static void usb_trace_u32(uint8_t ev, uint32_t a, uint32_t b) {
  uint32_t v[2] = {a, b};

  usb_trace(ev, v, 8U);
}
#define USB_TRACE(ev, data, len)    usb_trace((ev), (data), (len))
#define USB_TRACE_U32(ev, a, b)     usb_trace_u32((ev), (a), (b))
#else
#define USB_TRACE(ev, data, len)
#define USB_TRACE_U32(ev, a, b)
#endif

/*===========================================================================*/
/* Driver local definitions.                                                 */
/*===========================================================================*/

/* GUSBCFG bit missing from the OTGv1 header: 16-bit UTMI+ PHY interface,
   set by the SDK driver.*/
#define GUSBCFG_PHYIF           (1U << 3)

/* DCFG bits set or cleared by the SDK driver.*/
#define DCFG_DESCDMA            (1U << 23)
#define DCFG_PERSCHIVL_SDK      (1U << 24)

/* GINTSTS bit 6: global IN NAK effective.*/
#define GINTSTS_GINAKEFF_BIT    (1U << 6)

/* Turnaround time used by the SDK driver.*/
#define TRDT_VALUE              9U

/* AHB burst: INCR4, as the SDK driver.*/
#define HBSTLEN_VALUE           3U

/* FIFO RAM layout, in 32-bit words, as the SDK driver: RX FIFO first, then
   one TX FIFO per IN endpoint.*/
#define RX_FIFO_WORDS           64U
#define TX_FIFO_WORDS           32U
#define FIFO_WORDS_NEEDED       (RX_FIFO_WORDS +                            \
                                 (TX_FIFO_WORDS * (USB_MAX_ENDPOINTS + 1U)))

/* EP0 max packet size field code for 64 bytes (DIEPCTL0/DOEPCTL0 bits 1:0).*/
#define EP0_MPSIZ_64            0U

/* Busy wait bounds, in loop iterations. The waits are for internal core
   events that take microseconds; the bounds are well past that at any AHB
   clock the chip runs at.*/
#define WAIT_LOOPS              100000U

/* USB peripheral clock required by the full speed PHY.*/
#define USB_CLK_HZ              48000000U

/* USB pads (fixed: PINCTRL_SelUSB() accepts only these).*/
#define USB_PAD_DP              16U
#define USB_PAD_DM              17U

/* SYSCTRL_USBPhyConfig() pull-up selection: D+ (full speed device).*/
#define USB_PHY_PULLUP_DP       1U

/*===========================================================================*/
/* Driver exported variables.                                                */
/*===========================================================================*/

/** @brief USB1 driver identifier.*/
#if (ING916_USB_USE_USB1 == TRUE) || defined(__DOXYGEN__)
USBDriver USBD1;
#endif

/*===========================================================================*/
/* Driver local variables and types.                                         */
/*===========================================================================*/

/**
 * @brief   EP0 state.
 * @note    It is an union because IN and OUT endpoints are never used at the
 *          same time for EP0.
 */
static union {
  /**
   * @brief   IN EP0 state.
   */
  USBInEndpointState in;
  /**
   * @brief   OUT EP0 state.
   */
  USBOutEndpointState out;
} ep0_state;

/**
 * @brief   EP0 initialization structure.
 */
static const USBEndpointConfig ep0config = {
  USB_EP_MODE_TYPE_CTRL,
  _usb_ep0setup,
  _usb_ep0in,
  _usb_ep0out,
  0x40,
  0x40,
  &ep0_state.in,
  &ep0_state.out,
  1,
  NULL
};

/*===========================================================================*/
/* Driver local functions.                                                   */
/*===========================================================================*/

/**
 * @brief   Waits until all the bits in @p mask read as @p value.
 *
 * @return  true if the condition was met, false on timeout.
 */
static bool wait_reg(volatile uint32_t *reg, uint32_t mask, uint32_t value) {
  uint32_t n = WAIT_LOOPS;

  while ((*reg & mask) != value) {
    if (--n == 0U) {
      return false;
    }
  }
  return true;
}

static void otg_core_reset(USBDriver *usbp) {
  ing916_otg_t *otgp = usbp->otg;
  volatile uint32_t n;

  (void)wait_reg(&otgp->GRSTCTL, GRSTCTL_AHBIDL, GRSTCTL_AHBIDL);
  otgp->GRSTCTL |= GRSTCTL_CSRST;

  /* The SDK waits before touching the core again.*/
  for (n = 0U; n < 100U; n++) {
  }

  (void)wait_reg(&otgp->GRSTCTL, GRSTCTL_CSRST, 0U);
  (void)wait_reg(&otgp->GRSTCTL, GRSTCTL_AHBIDL, GRSTCTL_AHBIDL);
}

/**
 * @brief   Flushes a TX FIFO, or all of them with @p fifo = 0x10.
 * @details SDK sequence: global IN NAK on, flush, global IN NAK off.
 */
static void otg_txfifo_flush(USBDriver *usbp, uint32_t fifo) {
  ing916_otg_t *otgp = usbp->otg;

  if ((otgp->GINTSTS & GINTSTS_GINAKEFF_BIT) == 0U) {
    otgp->DCTL |= DCTL_SGINAK;
  }
  (void)wait_reg(&otgp->GINTSTS, GINTSTS_GINAKEFF_BIT, GINTSTS_GINAKEFF_BIT);
  (void)wait_reg(&otgp->GRSTCTL, GRSTCTL_AHBIDL, GRSTCTL_AHBIDL);
  (void)wait_reg(&otgp->GRSTCTL, GRSTCTL_TXFFLSH, 0U);
  otgp->GRSTCTL = GRSTCTL_TXFNUM(fifo) | GRSTCTL_TXFFLSH;
  (void)wait_reg(&otgp->GRSTCTL, GRSTCTL_TXFFLSH, 0U);
  otgp->DCTL |= DCTL_CGINAK;
}

/**
 * @brief   Flushes the RX FIFO.
 * @details SDK sequence: global OUT NAK on, flush, global OUT NAK off.
 */
static void otg_rxfifo_flush(USBDriver *usbp) {
  ing916_otg_t *otgp = usbp->otg;

  otgp->DCTL |= DCTL_SGONAK;
  (void)wait_reg(&otgp->DCTL, DCTL_GONSTS, DCTL_GONSTS);
  otgp->GRSTCTL |= GRSTCTL_RXFFLSH;
  (void)wait_reg(&otgp->GRSTCTL, GRSTCTL_RXFFLSH, 0U);
  otgp->DCTL |= DCTL_CGONAK;
}

/**
 * @brief   Sets up the FIFO RAM: RX FIFO, then one TX FIFO per IN endpoint.
 */
static void otg_fifo_setup(USBDriver *usbp) {
  ing916_otg_t *otgp = usbp->otg;
  uint32_t addr, i;

  otgp->GRXFSIZ  = RX_FIFO_WORDS;
  addr           = RX_FIFO_WORDS;
  otgp->DIEPTXF0 = DIEPTXF_INEPTXFD(TX_FIFO_WORDS) | DIEPTXF_INEPTXSA(addr);
  for (i = 0U; i < (uint32_t)USB_MAX_ENDPOINTS; i++) {
    addr += TX_FIFO_WORDS;
    otgp->DIEPTXF[i] = DIEPTXF_INEPTXFD(TX_FIFO_WORDS) |
                       DIEPTXF_INEPTXSA(addr);
  }
}

/**
 * @brief   Stops the transfer in progress on an IN endpoint, if any.
 * @details Databook sequence: NAK the endpoint, wait for the NAK to take
 *          effect, disable it, wait, flush its FIFO.
 */
static void otg_stop_in(USBDriver *usbp, usbep_t ep) {
  ing916_otg_t *otgp = usbp->otg;

  if ((otgp->ie[ep].DIEPCTL & DIEPCTL_EPENA) == 0U) {
    return;
  }
  otgp->ie[ep].DIEPCTL |= DIEPCTL_SNAK;
  (void)wait_reg(&otgp->ie[ep].DIEPINT, DIEPINT_INEPNE, DIEPINT_INEPNE);
  otgp->ie[ep].DIEPCTL |= DIEPCTL_EPDIS | DIEPCTL_SNAK;
  (void)wait_reg(&otgp->ie[ep].DIEPINT, DIEPINT_EPDISD, DIEPINT_EPDISD);
  otgp->ie[ep].DIEPINT = 0xFFFFFFFFU;
  otg_txfifo_flush(usbp, ep);
}

/**
 * @brief   Stops the transfer in progress on an OUT endpoint, if any.
 * @details Databook sequence for DMA mode: global OUT NAK, disable the
 *          endpoint, wait, release the global OUT NAK.
 * @note    Not for EP0, which cannot be disabled.
 */
static void otg_stop_out(USBDriver *usbp, usbep_t ep) {
  ing916_otg_t *otgp = usbp->otg;

  if ((ep == 0U) || ((otgp->oe[ep].DOEPCTL & DOEPCTL_EPENA) == 0U)) {
    return;
  }
  otgp->DCTL |= DCTL_SGONAK;
  (void)wait_reg(&otgp->GINTSTS, GINTSTS_GONAKEFF, GINTSTS_GONAKEFF);
  otgp->oe[ep].DOEPCTL |= DOEPCTL_EPDIS | DOEPCTL_SNAK;
  (void)wait_reg(&otgp->oe[ep].DOEPINT, DOEPINT_EPDISD, DOEPINT_EPDISD);
  otgp->oe[ep].DOEPINT = 0xFFFFFFFFU;
  otgp->DCTL |= DCTL_CGONAK;
}

/**
 * @brief   Stops the transfers on all endpoints but EP0.
 */
static void otg_stop_all(USBDriver *usbp) {
  usbep_t ep;

  for (ep = 1U; ep <= (usbep_t)USB_MAX_ENDPOINTS; ep++) {
    otg_stop_in(usbp, ep);
    otg_stop_out(usbp, ep);
  }
}

/**
 * @brief   Arms EP0 OUT: SETUP packets and one packet of data.
 * @details EP0 OUT cannot be disabled (its EPDIS bit is read-only), so it
 *          is reprogrammed whether or not it is still enabled, as the SDK
 *          driver and the Linux dwc2 driver do.
 *
 * @param[in] cnak      true to accept data now, false to leave data NAKed
 */
static void otg_ep0_out_arm(USBDriver *usbp, bool cnak) {
  ing916_otg_t *otgp = usbp->otg;

  otgp->oe[0].DOEPTSIZ = DOEPTSIZ_STUPCNT(3) | DOEPTSIZ_PKTCNT(1) |
                         DOEPTSIZ_XFRSIZ(ING916_USB_MAX_PACKET);
  otgp->oe[0].DOEPDMA  = (uint32_t)usbp->outbuf[0];
  otgp->oe[0].DOEPCTL |= DOEPCTL_EPENA | (cnak ? DOEPCTL_CNAK : 0U);
}

/**
 * @brief   Arms an OUT endpoint other than EP0 for one packet.
 */
static void otg_epn_out_arm(USBDriver *usbp, usbep_t ep) {
  ing916_otg_t *otgp = usbp->otg;
  uint32_t size = ((uint32_t)usbp->epc[ep]->out_maxsize + 3U) & ~3U;

  otgp->oe[ep].DOEPTSIZ = DOEPTSIZ_PKTCNT(1) | DOEPTSIZ_XFRSIZ(size);
  otgp->oe[ep].DOEPDMA  = (uint32_t)usbp->outbuf[ep];
  otgp->oe[ep].DOEPCTL |= DOEPCTL_EPENA | DOEPCTL_CNAK;
}

/**
 * @brief   Sends the next packet of an IN transfer.
 */
static void otg_in_send_next(USBDriver *usbp, usbep_t ep) {
  ing916_otg_t *otgp = usbp->otg;
  USBInEndpointState *isp = usbp->epc[ep]->in_state;
  size_t n = isp->txsize - isp->txcnt;

  if (n > usbp->epc[ep]->in_maxsize) {
    n = usbp->epc[ep]->in_maxsize;
  }
  if (n > 0U) {
    memcpy(usbp->inbuf[ep], isp->txbuf + isp->txcnt, n);
  }
  isp->pktsize = n;

  otgp->ie[ep].DIEPDMA  = (uint32_t)usbp->inbuf[ep];
  otgp->ie[ep].DIEPTSIZ = (ep == 0U ? 0U : DIEPTSIZ_MCNT(1)) |
                          DIEPTSIZ_PKTCNT(1) | DIEPTSIZ_XFRSIZ(n);
  otgp->ie[ep].DIEPCTL |= DIEPCTL_EPENA | DIEPCTL_CNAK;
}

/**
 * @brief   IN endpoint interrupt.
 */
static void otg_epin_handler(USBDriver *usbp, usbep_t ep) {
  ing916_otg_t *otgp = usbp->otg;
  uint32_t epint = otgp->ie[ep].DIEPINT;

  otgp->ie[ep].DIEPINT = epint;

  if ((epint & DIEPINT_XFRC) != 0U) {
    USBInEndpointState *isp;

    if ((usbp->epc[ep] == NULL) || (usbp->epc[ep]->in_state == NULL)) {
      return;
    }
    isp = usbp->epc[ep]->in_state;
    isp->txcnt += isp->pktsize;
    if (isp->txcnt < isp->txsize) {
      osalSysLockFromISR();
      otg_in_send_next(usbp, ep);
      osalSysUnlockFromISR();
      return;
    }
    _usb_isr_invoke_in_cb(usbp, ep);
  }
}

/**
 * @brief   EP0 OUT interrupt.
 */
static void otg_ep0out_handler(USBDriver *usbp, uint32_t epint) {
  ing916_otg_t *otgp = usbp->otg;

  if ((epint & DOEPINT_STUP) != 0U) {
    /* A SETUP packet cancels any EP0 OUT transfer still in progress, as in
       the SDK driver, which also ignores a transfer complete reported with
       it.*/
    usbp->ep0_out_busy = false;
    memcpy(usbp->setup_pkt, usbp->outbuf[0], 8U);
    USB_TRACE('S', usbp->setup_pkt, 8U);

    /* EP0 OUT is re-armed from the start of the buffer before the request
       is decoded, so that data or a new SETUP can arrive, and the data
       stays NAKed until the request asks for it.*/
    otg_ep0_out_arm(usbp, false);
    _usb_isr_invoke_setup_cb(usbp, 0U);
    return;
  }

  if ((epint & DOEPINT_XFRC) != 0U) {
    USBOutEndpointState *osp = usbp->epc[0]->out_state;
    size_t received, n;

    USB_TRACE_U32(usbp->ep0_out_busy ? 'O' : 'o',
                  otgp->oe[0].DOEPTSIZ, otgp->oe[0].DOEPCTL);
    if (!usbp->ep0_out_busy) {
      /* Nothing requested: data while NAKed cannot happen, so this is the
         end of a SETUP-only DMA transfer. Just re-arm.*/
      otg_ep0_out_arm(usbp, false);
      return;
    }

    received = ING916_USB_MAX_PACKET -
               (otgp->oe[0].DOEPTSIZ & DOEPTSIZ_XFRSIZ_MASK);
    n = osp->rxsize - osp->rxcnt;
    if (n > received) {
      n = received;
    }
    if ((n > 0U) && (osp->rxbuf != NULL)) {
      memcpy(osp->rxbuf + osp->rxcnt, usbp->outbuf[0], n);
    }
    osp->rxcnt += n;

    if ((received == usbp->epc[0]->out_maxsize) &&
        (osp->rxcnt < osp->rxsize)) {
      /* More data expected.*/
      otg_ep0_out_arm(usbp, true);
      return;
    }

    /* Transfer over: EP0 OUT goes back to waiting for SETUP packets.*/
    usbp->ep0_out_busy = false;
    otg_ep0_out_arm(usbp, false);
    _usb_isr_invoke_out_cb(usbp, 0U);
  }
}

/**
 * @brief   OUT endpoint interrupt, endpoints other than EP0.
 */
static void otg_epout_handler(USBDriver *usbp, usbep_t ep) {
  ing916_otg_t *otgp = usbp->otg;
  uint32_t epint = otgp->oe[ep].DOEPINT;

  otgp->oe[ep].DOEPINT = epint;

  if (ep == 0U) {
    otg_ep0out_handler(usbp, epint);
    return;
  }

  if ((epint & DOEPINT_XFRC) != 0U) {
    USBOutEndpointState *osp;
    uint32_t armed;
    size_t received, n;

    if ((usbp->epc[ep] == NULL) || (usbp->epc[ep]->out_state == NULL)) {
      return;
    }
    osp = usbp->epc[ep]->out_state;

    armed    = ((uint32_t)usbp->epc[ep]->out_maxsize + 3U) & ~3U;
    received = armed - (otgp->oe[ep].DOEPTSIZ & DOEPTSIZ_XFRSIZ_MASK);
    n = osp->rxsize - osp->rxcnt;
    if (n > received) {
      n = received;
    }
    if ((n > 0U) && (osp->rxbuf != NULL)) {
      memcpy(osp->rxbuf + osp->rxcnt, usbp->outbuf[ep], n);
    }
    osp->rxcnt += n;

    if ((received == usbp->epc[ep]->out_maxsize) &&
        (osp->rxcnt < osp->rxsize)) {
      osalSysLockFromISR();
      otg_epn_out_arm(usbp, ep);
      osalSysUnlockFromISR();
      return;
    }
    _usb_isr_invoke_out_cb(usbp, ep);
  }
}

/**
 * @brief   USB shared ISR.
 */
static void usb_lld_serve_interrupt(USBDriver *usbp) {
  ing916_otg_t *otgp = usbp->otg;
  uint32_t sts, src;
  usbep_t ep;

  sts  = otgp->GINTSTS;
  sts &= otgp->GINTMSK;
  otgp->GINTSTS = sts;

  /* Reset. Unlike the OTGv1 driver this does not return: an enumeration
     done reported in the same interrupt must not be lost, it arms EP0.*/
  if ((sts & GINTSTS_USBRST) != 0U) {
    USB_TRACE_U32('R', otgp->PCGCCTL, otgp->DSTS);
    /* A reset can end a suspend too: the PHY clock must run again.*/
    otgp->PCGCCTL &= ~(PCGCCTL_STPPCLK | PCGCCTL_GATEHCLK);
    _usb_reset(usbp);
  }

  /* Enumeration done: EP0 is set to 64 bytes and starts waiting for SETUP
     packets, as in the SDK driver.*/
  if ((sts & GINTSTS_ENUMDNE) != 0U) {
    USB_TRACE_U32('E', sts, otgp->DSTS);
    otgp->ie[0].DIEPCTL = (otgp->ie[0].DIEPCTL & ~DIEPCTL_MPSIZ_MASK) |
                          DIEPCTL_MPSIZ(EP0_MPSIZ_64);
    otg_ep0_out_arm(usbp, false);
  }

  /* Wake-up.*/
  if ((sts & GINTSTS_WKUPINT) != 0U) {
    USB_TRACE_U32('W', otgp->PCGCCTL, otgp->DSTS);
    otgp->PCGCCTL &= ~(PCGCCTL_STPPCLK | PCGCCTL_GATEHCLK);
    otgp->DCTL &= ~DCTL_RWUSIG;
    _usb_wakeup(usbp);
  }

  /* Suspend: transfers in progress are stopped, the upper layer tells the
     waiting threads, and the PHY clock is stopped to save power, as the SDK
     driver does (it waits 20 cycles after, "required by HW"). The core still
     sees the bus resuming or being reset; the wake-up, SOF and reset paths
     and usb_lld_wakeup_host() start the clock again.*/
  if ((sts & GINTSTS_USBSUSP) != 0U) {
    USB_TRACE_U32('U', sts, otgp->DSTS);
    otg_stop_all(usbp);
    _usb_suspend(usbp);
    /* Not if the bus already resumed (both flagged in this interrupt).*/
    if ((sts & GINTSTS_WKUPINT) == 0U) {
      otgp->PCGCCTL |= PCGCCTL_STPPCLK;
      for (unsigned i = 0U; i < 20U; i++) {
        __NOP();
      }
    }
  }

  /* Start of frame.*/
  if ((sts & GINTSTS_SOF) != 0U) {
    /* SOF is also used to detect the bus resuming after a remote wake-up,
       it is disabled again when nobody else needs it.*/
    if (usbp->config->sof_cb == NULL) {
      otgp->GINTMSK &= ~GINTMSK_SOFM;
    }
    if (usbp->state == USB_SUSPENDED) {
      USB_TRACE_U32('F', otgp->PCGCCTL, otgp->DSTS);
      otgp->PCGCCTL &= ~(PCGCCTL_STPPCLK | PCGCCTL_GATEHCLK);
      _usb_wakeup(usbp);
    }
    _usb_isr_invoke_sof_cb(usbp);
  }

  /* Endpoints. IN before OUT, as the SDK driver: when the last IN packet
     of a control read and the host's status OUT are reported together,
     the IN completion requests the status stage before the OUT completion
     is processed.*/
  src = otgp->DAINT & otgp->DAINTMSK;
  if ((sts & GINTSTS_IEPINT) != 0U) {
    for (ep = 0U; ep <= (usbep_t)USB_MAX_ENDPOINTS; ep++) {
      if ((src & DAINTMSK_IEPM(ep)) != 0U) {
        otg_epin_handler(usbp, ep);
      }
    }
  }
  if ((sts & GINTSTS_OEPINT) != 0U) {
    for (ep = 0U; ep <= (usbep_t)USB_MAX_ENDPOINTS; ep++) {
      if ((src & DAINTMSK_OEPM(ep)) != 0U) {
        otg_epout_handler(usbp, ep);
      }
    }
  }
}

/*===========================================================================*/
/* Driver interrupt handlers.                                                */
/*===========================================================================*/

#if (ING916_USB_USE_USB1 == TRUE) || defined(__DOXYGEN__)
/**
 * @brief   USB interrupt handler, registered as the platform's USB IRQ
 *          callback.
 *
 * @isr
 */
static ING916_IRQ_HANDLER(usb_irq_handler) {

  OSAL_IRQ_PROLOGUE();

  usb_lld_serve_interrupt((USBDriver *)user_data);

  OSAL_IRQ_EPILOGUE();
  return 0U;
}
#endif

/*===========================================================================*/
/* Driver exported functions.                                                */
/*===========================================================================*/

/**
 * @brief   Low level USB driver initialization.
 *
 * @notapi
 */
void usb_lld_init(void) {

#if ING916_USB_USE_USB1 == TRUE
  usbObjectInit(&USBD1);
  USBD1.otg = ING916_OTG;
#endif
}

/**
 * @brief   Configures and activates the USB peripheral.
 * @details Clocks: the USB block needs 48 MHz, derived from the PLL with a
 *          divider of 1..15; the AHB clock is raised to PLL/4 (the SDK
 *          example's setting) if it is below @p ING916_USB_MIN_HCLK.
 *
 * @param[in] usbp      pointer to the @p USBDriver object
 * @return              The operation status.
 * @retval HAL_RET_SUCCESS      if the peripheral is started.
 * @retval HAL_RET_CONFIG_ERROR if the clocks cannot be set up.
 *
 * @notapi
 */
msg_t usb_lld_start(USBDriver *usbp) {
  ing916_otg_t *otgp = usbp->otg;

  if (usbp->state == USB_STOP) {
    uint32_t pll = SYSCTRL_GetPLLClk();

    /* USB clock: PLL / n = 48 MHz.*/
    if (SYSCTRL_GetClk(SYSCTRL_ITEM_APB_USB) != USB_CLK_HZ) {
      uint32_t div = pll / USB_CLK_HZ;

      if ((pll == 0U) || ((pll % USB_CLK_HZ) != 0U) ||
          (div < 1U) || (div > 15U)) {
        return HAL_RET_CONFIG_ERROR;
      }
      SYSCTRL_SelectUSBClk((SYSCTRL_ClkMode)((uint32_t)SYSCTRL_CLK_PLL_DIV_1 +
                                             div - 1U));
    }

    /* AHB clock.*/
    if (SYSCTRL_GetHClk() < ING916_USB_MIN_HCLK) {
      if ((pll / 4U) < ING916_USB_MIN_HCLK) {
        return HAL_RET_CONFIG_ERROR;
      }
      SYSCTRL_SelectHClk(SYSCTRL_CLK_PLL_DIV_4);
    }

#if ING916_USB_USE_USB1 == TRUE
    if (&USBD1 == usbp) {
      /* Clock on, pads to USB, PHY on with the D+ pull-up.*/
      SYSCTRL_ClearClkGateMulti(1U << SYSCTRL_ITEM_APB_USB);
      (void)PINCTRL_SelUSB(USB_PAD_DP, USB_PAD_DM);
      SYSCTRL_USBPhyConfig(1U, USB_PHY_PULLUP_DP);

      ing916IrqRegister(PLATFORM_CB_IRQ_USB, usb_irq_handler, usbp);
    }
#endif

    /* Core setup, SDK sequence: full speed serial PHY, core reset, DMA.*/
    otgp->GUSBCFG |= GUSBCFG_PHYSEL;
    otg_core_reset(usbp);
    otgp->GAHBCFG  = GAHBCFG_DMAEN | GAHBCFG_HBSTLEN(HBSTLEN_VALUE);
    otgp->GUSBCFG  = (otgp->GUSBCFG & ~GUSBCFG_TRDT_MASK) |
                     GUSBCFG_PHYIF | GUSBCFG_TRDT(TRDT_VALUE);

    /* Disconnected until usbConnectBus().*/
    otgp->DCTL |= DCTL_SDIS;

    /* Full speed, address 0, buffer DMA (not descriptor DMA).*/
    otgp->DCFG = (otgp->DCFG & ~(DCFG_DAD_MASK | DCFG_DESCDMA |
                                 DCFG_NZLSOHSK | DCFG_DSPD_MASK)) |
                 DCFG_DSPD_FS11 | DCFG_PERSCHIVL_SDK;

    /* PHY clock running.*/
    otgp->PCGCCTL = 0U;

    /* The SDK's FIFO layout must fit the core's FIFO RAM.*/
    osalDbgAssert(GHWCFG3_DFIFODEPTH(otgp->GHWCFG3) >= FIFO_WORDS_NEEDED,
                  "FIFO RAM too small");
    otg_fifo_setup(usbp);
    otg_txfifo_flush(usbp, 0x10U);
    otg_rxfifo_flush(usbp);

    /* Device interrupts: only reset, enumeration, suspend and wake-up until
       the bus is reset.*/
    otgp->DIEPMSK  = 0U;
    otgp->DOEPMSK  = 0U;
    otgp->DAINTMSK = 0U;
    otgp->GINTMSK  = GINTMSK_ENUMDNEM | GINTMSK_USBRSTM | GINTMSK_USBSUSPM |
                     GINTMSK_WKUM |
                     (usbp->config->sof_cb != NULL ? GINTMSK_SOFM : 0U);

    /* Clears all pending IRQs, then global interrupts enable.*/
    otgp->GOTGINT  = 0xFFFFFFFFU;
    otgp->GINTSTS  = 0xFFFFFFFFU;
    otgp->GAHBCFG |= GAHBCFG_GINTMSK;
  }

  return HAL_RET_SUCCESS;
}

/**
 * @brief   Deactivates the USB peripheral.
 *
 * @param[in] usbp      pointer to the @p USBDriver object
 *
 * @notapi
 */
void usb_lld_stop(USBDriver *usbp) {
  ing916_otg_t *otgp = usbp->otg;

  if (usbp->state != USB_STOP) {
    otgp->DAINTMSK = 0U;
    otgp->GINTMSK  = 0U;
    otgp->GAHBCFG  = 0U;
    otgp->DCTL    |= DCTL_SDIS;

#if ING916_USB_USE_USB1 == TRUE
    if (&USBD1 == usbp) {
      ing916IrqUnregister(PLATFORM_CB_IRQ_USB);
      SYSCTRL_USBPhyConfig(0U, 0U);
      SYSCTRL_SetClkGateMulti(1U << SYSCTRL_ITEM_APB_USB);
    }
#endif
  }
}

/**
 * @brief   USB low level reset routine.
 *
 * @param[in] usbp      pointer to the @p USBDriver object
 *
 * @notapi
 */
void usb_lld_reset(USBDriver *usbp) {
  ing916_otg_t *otgp = usbp->otg;
  unsigned i;

  otgp->DCTL &= ~DCTL_RWUSIG;

  /* Transfers in progress stopped, so that no endpoint is reprogrammed
     while enabled (EP0 OUT excepted, it cannot be disabled and is
     reprogrammed on enumeration done).*/
  for (i = 0U; i <= (unsigned)USB_MAX_ENDPOINTS; i++) {
    otg_stop_in(usbp, (usbep_t)i);
    otg_stop_out(usbp, (usbep_t)i);
  }

  /* All endpoints NAKed and inactive, interrupts cleared.*/
  for (i = 0U; i <= (unsigned)USB_MAX_ENDPOINTS; i++) {
    otgp->ie[i].DIEPCTL = DIEPCTL_SNAK;
    otgp->oe[i].DOEPCTL = DOEPCTL_SNAK;
    otgp->ie[i].DIEPINT = 0xFFFFFFFFU;
    otgp->oe[i].DOEPINT = 0xFFFFFFFFU;
  }

  otg_fifo_setup(usbp);
  otg_txfifo_flush(usbp, 0x10U);
  otg_rxfifo_flush(usbp);

  /* Address zero.*/
  otgp->DCFG &= ~DCFG_DAD_MASK;

  /* Endpoint interrupts. AHB errors are left masked: there is nothing to
     do about them but see the transfer never complete.*/
  otgp->GINTMSK  |= GINTMSK_OEPM | GINTMSK_IEPM;
  otgp->DIEPMSK   = DIEPMSK_XFRCM;
  otgp->DOEPMSK   = DOEPMSK_STUPM | DOEPMSK_XFRCM;
  otgp->DAINTMSK  = DAINTMSK_OEPM(0) | DAINTMSK_IEPM(0);

  /* EP0 initialization, it is a special case. It starts receiving SETUP
     packets on enumeration done.*/
  usbp->epc[0] = &ep0config;
  usbp->ep0_out_busy = false;
  otgp->oe[0].DOEPCTL = DOEPCTL_USBAEP | DOEPCTL_EPTYP_CTRL |
                        DOEPCTL_MPSIZ(EP0_MPSIZ_64) | DOEPCTL_SNAK;
  otgp->ie[0].DIEPTSIZ = 0U;
  otgp->ie[0].DIEPCTL = DIEPCTL_USBAEP | DIEPCTL_EPTYP_CTRL |
                        DIEPCTL_TXFNUM(0) | DIEPCTL_MPSIZ(EP0_MPSIZ_64) |
                        DIEPCTL_SNAK;
}

/**
 * @brief   Sets the USB address.
 *
 * @param[in] usbp      pointer to the @p USBDriver object
 *
 * @notapi
 */
void usb_lld_set_address(USBDriver *usbp) {
  ing916_otg_t *otgp = usbp->otg;

  otgp->DCFG = (otgp->DCFG & ~DCFG_DAD_MASK) | DCFG_DAD(usbp->address);
}

/**
 * @brief   Enables an endpoint.
 * @note    Isochronous endpoints and packets larger than 64 bytes are not
 *          supported.
 *
 * @param[in] usbp      pointer to the @p USBDriver object
 * @param[in] ep        endpoint number
 *
 * @notapi
 */
void usb_lld_init_endpoint(USBDriver *usbp, usbep_t ep) {
  ing916_otg_t *otgp = usbp->otg;
  const USBEndpointConfig *epcp = usbp->epc[ep];
  uint32_t ctl;

  osalDbgAssert((epcp->in_maxsize <= ING916_USB_MAX_PACKET) &&
                (epcp->out_maxsize <= ING916_USB_MAX_PACKET),
                "packet size not supported");

  /* IN and OUT common parameters.*/
  switch (epcp->ep_mode & USB_EP_MODE_TYPE) {
  case USB_EP_MODE_TYPE_CTRL:
    ctl = DIEPCTL_SD0PID | DIEPCTL_USBAEP | DIEPCTL_EPTYP_CTRL;
    break;
  case USB_EP_MODE_TYPE_BULK:
    ctl = DIEPCTL_SD0PID | DIEPCTL_USBAEP | DIEPCTL_EPTYP_BULK;
    break;
  case USB_EP_MODE_TYPE_INTR:
    ctl = DIEPCTL_SD0PID | DIEPCTL_USBAEP | DIEPCTL_EPTYP_INTR;
    break;
  default:
    osalDbgAssert(false, "isochronous endpoints not supported");
    return;
  }

  /* OUT endpoint activation or deactivation.*/
  otg_stop_out(usbp, ep);
  otgp->oe[ep].DOEPTSIZ = 0U;
  if (epcp->out_state != NULL) {
    otgp->oe[ep].DOEPCTL = ctl | DOEPCTL_SNAK |
                           DOEPCTL_MPSIZ(epcp->out_maxsize);
    otgp->DAINTMSK |= DAINTMSK_OEPM(ep);
  }
  else {
    otgp->oe[ep].DOEPCTL &= ~DOEPCTL_USBAEP;
    otgp->DAINTMSK &= ~DAINTMSK_OEPM(ep);
  }

  /* IN endpoint activation or deactivation, TX FIFO n for endpoint n.*/
  otg_stop_in(usbp, ep);
  otgp->ie[ep].DIEPTSIZ = 0U;
  if (epcp->in_state != NULL) {
    otg_txfifo_flush(usbp, ep);
    otgp->ie[ep].DIEPCTL = ctl | DIEPCTL_SNAK | DIEPCTL_TXFNUM(ep) |
                           DIEPCTL_MPSIZ(epcp->in_maxsize);
    otgp->DAINTMSK |= DAINTMSK_IEPM(ep);
  }
  else {
    otgp->ie[ep].DIEPCTL &= ~DIEPCTL_USBAEP;
    otgp->DAINTMSK &= ~DAINTMSK_IEPM(ep);
  }
}

/**
 * @brief   Disables all the active endpoints except the endpoint zero.
 *
 * @param[in] usbp      pointer to the @p USBDriver object
 *
 * @notapi
 */
void usb_lld_disable_endpoints(USBDriver *usbp) {
  ing916_otg_t *otgp = usbp->otg;
  usbep_t ep;

  otg_stop_all(usbp);
  for (ep = 1U; ep <= (usbep_t)USB_MAX_ENDPOINTS; ep++) {
    otgp->ie[ep].DIEPCTL &= ~DIEPCTL_USBAEP;
    otgp->oe[ep].DOEPCTL &= ~DOEPCTL_USBAEP;
  }
  otgp->DAINTMSK = DAINTMSK_OEPM(0) | DAINTMSK_IEPM(0);
}

/**
 * @brief   Returns the status of an OUT endpoint.
 *
 * @param[in] usbp      pointer to the @p USBDriver object
 * @param[in] ep        endpoint number
 * @return              The endpoint status.
 * @retval EP_STATUS_DISABLED The endpoint is not active.
 * @retval EP_STATUS_STALLED  The endpoint is stalled.
 * @retval EP_STATUS_ACTIVE   The endpoint is active.
 *
 * @notapi
 */
usbepstatus_t usb_lld_get_status_out(USBDriver *usbp, usbep_t ep) {
  uint32_t ctl = usbp->otg->oe[ep].DOEPCTL;

  if ((ctl & DOEPCTL_USBAEP) == 0U) {
    return EP_STATUS_DISABLED;
  }
  if ((ctl & DOEPCTL_STALL) != 0U) {
    return EP_STATUS_STALLED;
  }
  return EP_STATUS_ACTIVE;
}

/**
 * @brief   Returns the status of an IN endpoint.
 *
 * @param[in] usbp      pointer to the @p USBDriver object
 * @param[in] ep        endpoint number
 * @return              The endpoint status.
 * @retval EP_STATUS_DISABLED The endpoint is not active.
 * @retval EP_STATUS_STALLED  The endpoint is stalled.
 * @retval EP_STATUS_ACTIVE   The endpoint is active.
 *
 * @notapi
 */
usbepstatus_t usb_lld_get_status_in(USBDriver *usbp, usbep_t ep) {
  uint32_t ctl = usbp->otg->ie[ep].DIEPCTL;

  if ((ctl & DIEPCTL_USBAEP) == 0U) {
    return EP_STATUS_DISABLED;
  }
  if ((ctl & DIEPCTL_STALL) != 0U) {
    return EP_STATUS_STALLED;
  }
  return EP_STATUS_ACTIVE;
}

/**
 * @brief   Reads a setup packet from the dedicated packet buffer.
 * @details This function must be invoked in the context of the @p setup_cb
 *          callback in order to read the received setup packet.
 *
 * @param[in] usbp      pointer to the @p USBDriver object
 * @param[in] ep        endpoint number
 * @param[out] buf      buffer where to copy the packet data
 *
 * @notapi
 */
void usb_lld_read_setup(USBDriver *usbp, usbep_t ep, uint8_t *buf) {

  (void)ep;
  memcpy(buf, usbp->setup_pkt, 8U);
}

/**
 * @brief   Starts a receive operation on an OUT endpoint.
 *
 * @param[in] usbp      pointer to the @p USBDriver object
 * @param[in] ep        endpoint number
 *
 * @notapi
 */
void usb_lld_start_out(USBDriver *usbp, usbep_t ep) {

  if (ep == 0U) {
    usbp->ep0_out_busy = true;
    otg_ep0_out_arm(usbp, true);
  }
  else {
    otg_epn_out_arm(usbp, ep);
  }
}

/**
 * @brief   Starts a transmit operation on an IN endpoint.
 *
 * @param[in] usbp      pointer to the @p USBDriver object
 * @param[in] ep        endpoint number
 *
 * @notapi
 */
void usb_lld_start_in(USBDriver *usbp, usbep_t ep) {

  USB_TRACE_U32('I', ep, usbp->epc[ep]->in_state->txsize);
  otg_in_send_next(usbp, ep);
}

/**
 * @brief   Brings an OUT endpoint in the stalled state.
 * @note    The core clears an EP0 stall by itself when the next SETUP
 *          packet arrives; EP0 OUT stays armed for it.
 *
 * @param[in] usbp      pointer to the @p USBDriver object
 * @param[in] ep        endpoint number
 *
 * @notapi
 */
void usb_lld_stall_out(USBDriver *usbp, usbep_t ep) {

  USB_TRACE_U32('t', ep, (uint32_t)__builtin_return_address(0));
  usbp->otg->oe[ep].DOEPCTL |= DOEPCTL_STALL;
  if (ep == 0U) {
    usbp->ep0_out_busy = false;
    otg_ep0_out_arm(usbp, false);
  }
}

/**
 * @brief   Brings an IN endpoint in the stalled state.
 *
 * @param[in] usbp      pointer to the @p USBDriver object
 * @param[in] ep        endpoint number
 *
 * @notapi
 */
void usb_lld_stall_in(USBDriver *usbp, usbep_t ep) {

  USB_TRACE_U32('T', ep, (uint32_t)__builtin_return_address(0));
  usbp->otg->ie[ep].DIEPCTL |= DIEPCTL_STALL;
}

/**
 * @brief   Brings an OUT endpoint in the active state.
 * @details Also resets the data toggle, as CLEAR_FEATURE(ENDPOINT_HALT)
 *          requires.
 *
 * @param[in] usbp      pointer to the @p USBDriver object
 * @param[in] ep        endpoint number
 *
 * @notapi
 */
void usb_lld_clear_out(USBDriver *usbp, usbep_t ep) {
  uint32_t ctl = usbp->otg->oe[ep].DOEPCTL & ~DOEPCTL_STALL;

  if (ep != 0U) {
    ctl |= DOEPCTL_SD0PID;
  }
  usbp->otg->oe[ep].DOEPCTL = ctl;
}

/**
 * @brief   Brings an IN endpoint in the active state.
 * @details Also resets the data toggle, as CLEAR_FEATURE(ENDPOINT_HALT)
 *          requires.
 *
 * @param[in] usbp      pointer to the @p USBDriver object
 * @param[in] ep        endpoint number
 *
 * @notapi
 */
void usb_lld_clear_in(USBDriver *usbp, usbep_t ep) {
  uint32_t ctl = usbp->otg->ie[ep].DIEPCTL & ~DIEPCTL_STALL;

  if (ep != 0U) {
    ctl |= DIEPCTL_SD0PID;
  }
  usbp->otg->ie[ep].DIEPCTL = ctl;
}

#endif /* HAL_USE_USB == TRUE */

/** @} */
