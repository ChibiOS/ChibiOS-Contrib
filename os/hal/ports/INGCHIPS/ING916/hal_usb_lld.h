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
 * @file    ING916/hal_usb_lld.h
 * @brief   ING916 USB subsystem low level driver header.
 * @details The ING916 USB block is a Synopsys DWC2 core, full speed only.
 *          This driver runs it in buffer DMA mode, the mode the INGCHIPS SDK
 *          driver (and so the stock keyboard firmware) uses. Data moves one
 *          packet at a time through per-endpoint bounce buffers, because the
 *          DMA engine needs word-aligned buffers and QMK passes any address.
 *          Structures and API follow the ChibiOS OTGv1 driver, so QMK's
 *          endpoint initializers work unchanged.
 *
 * @addtogroup USB
 * @{
 */

#ifndef HAL_USB_LLD_H
#define HAL_USB_LLD_H

#if (HAL_USE_USB == TRUE) || defined(__DOXYGEN__)

#include "ing916_otg.h"

/*===========================================================================*/
/* Driver constants.                                                         */
/*===========================================================================*/

/**
 * @brief   Status stage handling method.
 */
#define USB_EP0_STATUS_STAGE                USB_EP0_STATUS_STAGE_SW

/**
 * @brief   The address can be changed immediately upon packet reception.
 */
#define USB_SET_ADDRESS_MODE                USB_EARLY_SET_ADDRESS

/**
 * @brief   Method for set address acknowledge.
 */
#define USB_SET_ADDRESS_ACK_HANDLING        USB_SET_ADDRESS_ACK_SW

/**
 * @brief   usb_lld_start() returns a status.
 */
#define USB_LLD_ENHANCED_API

/**
 * @brief   Maximum endpoint address, besides EP0.
 * @note    The SDK driver's DIEP_NUM / DOEP_NUM.
 */
#define USB_MAX_ENDPOINTS                   5

/**
 * @brief   Largest packet the driver handles.
 * @note    Full speed bulk, interrupt and control endpoints. Isochronous
 *          endpoints are not supported.
 */
#define ING916_USB_MAX_PACKET               64U

/*===========================================================================*/
/* Driver pre-compile time settings.                                         */
/*===========================================================================*/

/**
 * @brief   USB driver enable switch.
 */
#if !defined(ING916_USB_USE_USB1) || defined(__DOXYGEN__)
#define ING916_USB_USE_USB1                 FALSE
#endif

/**
 * @brief   Lowest acceptable AHB clock for the USB core, in Hz.
 * @details If the AHB clock is lower when the driver starts, it is raised to
 *          PLL/4, as the SDK's USB example does.
 */
#if !defined(ING916_USB_MIN_HCLK) || defined(__DOXYGEN__)
#define ING916_USB_MIN_HCLK                 30000000U
#endif

/**
 * @brief   Host wake-up procedure duration, in milliseconds.
 */
#if !defined(ING916_USB_HOST_WAKEUP_DURATION) || defined(__DOXYGEN__)
#define ING916_USB_HOST_WAKEUP_DURATION     2
#endif

/*===========================================================================*/
/* Derived constants and error checks.                                       */
/*===========================================================================*/

#if (ING916_USB_USE_USB1 == TRUE) && (ING916_HAS_USB != TRUE)
#error "USB not present in the selected device"
#endif

#if ING916_USB_USE_USB1 != TRUE
#error "USB driver activated but no USB peripheral assigned"
#endif

#if (ING916_USB_HOST_WAKEUP_DURATION < 2) ||                                \
    (ING916_USB_HOST_WAKEUP_DURATION > 15)
#error "invalid ING916_USB_HOST_WAKEUP_DURATION setting, it must be between 2 and 15"
#endif

/*===========================================================================*/
/* Driver data structures and types.                                         */
/*===========================================================================*/

/**
 * @brief   Type of an IN endpoint state structure.
 */
typedef struct {
  /**
   * @brief   Requested transmit transfer size.
   */
  size_t                        txsize;
  /**
   * @brief   Transmitted bytes so far.
   */
  size_t                        txcnt;
  /**
   * @brief   Pointer to the transmission linear buffer.
   */
  const uint8_t                 *txbuf;
#if (USB_USE_WAIT == TRUE) || defined(__DOXYGEN__)
  /**
   * @brief   Waiting thread.
   */
  thread_reference_t            thread;
#endif
  /* End of the mandatory fields.*/
  /**
   * @brief   Size of the packet in flight.
   */
  size_t                        pktsize;
} USBInEndpointState;

/**
 * @brief   Type of an OUT endpoint state structure.
 */
typedef struct {
  /**
   * @brief   Requested receive transfer size.
   */
  size_t                        rxsize;
  /**
   * @brief   Received bytes so far.
   */
  size_t                        rxcnt;
  /**
   * @brief   Pointer to the receive linear buffer.
   */
  uint8_t                       *rxbuf;
#if (USB_USE_WAIT == TRUE) || defined(__DOXYGEN__)
  /**
   * @brief   Waiting thread.
   */
  thread_reference_t            thread;
#endif
  /* End of the mandatory fields.*/
} USBOutEndpointState;

/**
 * @brief   Type of an USB endpoint configuration structure.
 * @note    Platform specific restrictions may apply to endpoints.
 */
typedef struct {
  /**
   * @brief   Type and mode of the endpoint.
   */
  uint32_t                      ep_mode;
  /**
   * @brief   Setup packet notification callback.
   * @details This callback is invoked when a setup packet has been
   *          received.
   * @post    The application must immediately call @p usbReadPacket() in
   *          order to access the received packet.
   * @note    This field is only valid for @p USB_EP_MODE_TYPE_CTRL
   *          endpoints, it should be set to @p NULL for other endpoint
   *          types.
   */
  usbepcallback_t               setup_cb;
  /**
   * @brief   IN endpoint notification callback.
   * @details This field must be set to @p NULL if callback is not required.
   */
  usbepcallback_t               in_cb;
  /**
   * @brief   OUT endpoint notification callback.
   * @details This field must be set to @p NULL if callback is not required.
   */
  usbepcallback_t               out_cb;
  /**
   * @brief   IN endpoint maximum packet size.
   * @details This field must be set to zero if the IN endpoint is not used.
   */
  uint16_t                      in_maxsize;
  /**
   * @brief   OUT endpoint maximum packet size.
   * @details This field must be set to zero if the OUT endpoint is not used.
   */
  uint16_t                      out_maxsize;
  /**
   * @brief   @p USBEndpointState associated to the IN endpoint.
   * @details This field must be set to @p NULL if the IN endpoint is not
   *          used.
   */
  USBInEndpointState            *in_state;
  /**
   * @brief   @p USBEndpointState associated to the OUT endpoint.
   * @details This field must be set to @p NULL if the OUT endpoint is not
   *          used.
   */
  USBOutEndpointState           *out_state;
  /* End of the mandatory fields.*/
  /**
   * @brief   Unused, kept for OTGv1 compatibility (QMK sets it).
   */
  uint16_t                      in_multiplier;
  /**
   * @brief   Unused, kept for OTGv1 compatibility (QMK sets it).
   */
  uint8_t                       *setup_buf;
} USBEndpointConfig;

/**
 * @brief   Type of an USB driver configuration structure.
 */
typedef struct {
  /**
   * @brief   USB events callback.
   * @details This callback is invoked when an USB driver event is registered.
   */
  usbeventcb_t                  event_cb;
  /**
   * @brief   Device GET_DESCRIPTOR request callback.
   * @note    This callback is mandatory and cannot be set to @p NULL.
   */
  usbgetdescriptor_t            get_descriptor_cb;
  /**
   * @brief   Requests hook callback.
   * @details This hook allows to be notified of standard requests or to
   *          handle non standard requests.
   */
  usbreqhandler_t               requests_hook_cb;
  /**
   * @brief   Start Of Frame callback.
   */
  usbcallback_t                 sof_cb;
  /* End of the mandatory fields.*/
} USBConfig;

/**
 * @brief   Structure representing an USB driver.
 */
struct USBDriver {
  /**
   * @brief   Driver state.
   */
  usbstate_t                    state;
  /**
   * @brief   Current configuration data.
   */
  const USBConfig               *config;
  /**
   * @brief   Bit map of the transmitting IN endpoints.
   */
  uint16_t                      transmitting;
  /**
   * @brief   Bit map of the receiving OUT endpoints.
   */
  uint16_t                      receiving;
  /**
   * @brief   Active endpoints configurations.
   */
  const USBEndpointConfig       *epc[USB_MAX_ENDPOINTS + 1];
  /**
   * @brief   Fields available to user, it can be used to associate an
   *          application-defined handler to an IN endpoint.
   * @note    The base class array is indexed by endpoint number - 1.
   */
  void                          *in_params[USB_MAX_ENDPOINTS];
  /**
   * @brief   Fields available to user, it can be used to associate an
   *          application-defined handler to an OUT endpoint.
   * @note    The base class array is indexed by endpoint number - 1.
   */
  void                          *out_params[USB_MAX_ENDPOINTS];
  /**
   * @brief   Endpoint 0 state.
   */
  usbep0state_t                 ep0state;
  /**
   * @brief   Next position in the buffer to be transferred through endpoint 0.
   */
  uint8_t                       *ep0next;
  /**
   * @brief   Number of bytes yet to be transferred through endpoint 0.
   */
  size_t                        ep0n;
  /**
   * @brief   Endpoint 0 end transaction callback.
   */
  usbcallback_t                 ep0endcb;
  /**
   * @brief   Setup packet buffer.
   */
  uint8_t                       setup[8];
  /**
   * @brief   Current USB device status.
   */
  uint16_t                      status;
  /**
   * @brief   Assigned USB address.
   */
  uint8_t                       address;
  /**
   * @brief   Current USB device configuration.
   */
  uint8_t                       configuration;
  /**
   * @brief   State of the driver when a suspend happened.
   */
  usbstate_t                    saved_state;
#if defined(USB_DRIVER_EXT_FIELDS)
  USB_DRIVER_EXT_FIELDS
#endif
  /* End of the mandatory fields.*/
  /**
   * @brief   Pointer to the USB registers block.
   */
  ing916_otg_t                  *otg;
  /**
   * @brief   The last SETUP packet, copied out of the DMA buffer.
   */
  uint8_t                       setup_pkt[8];
  /**
   * @brief   An EP0 OUT transfer (data or status stage) is in progress.
   */
  bool                          ep0_out_busy;
  /**
   * @brief   IN bounce buffers, one per endpoint.
   */
  uint32_t                      inbuf[USB_MAX_ENDPOINTS + 1]
                                     [ING916_USB_MAX_PACKET / 4U];
  /**
   * @brief   OUT bounce buffers, one per endpoint. EP0's also receives the
   *          SETUP packets, up to three back to back.
   */
  uint32_t                      outbuf[USB_MAX_ENDPOINTS + 1]
                                      [ING916_USB_MAX_PACKET / 4U];
};

/*===========================================================================*/
/* Driver macros.                                                            */
/*===========================================================================*/

/**
 * @brief   Returns the exact size of a receive transaction.
 * @details The received size can be different from the size specified in
 *          @p usbStartReceiveI() because the last packet could have a size
 *          different from the expected one.
 *
 * @param[in] usbp      pointer to the @p USBDriver object
 * @param[in] ep        endpoint number
 * @return              Received data size.
 *
 * @notapi
 */
#define usb_lld_get_transaction_size(usbp, ep)                              \
  ((usbp)->epc[ep]->out_state->rxcnt)

/**
 * @brief   Connects the USB device.
 *
 * @api
 */
#define usb_lld_connect_bus(usbp) ((usbp)->otg->DCTL &= ~DCTL_SDIS)

/**
 * @brief   Disconnect the USB device.
 *
 * @api
 */
#define usb_lld_disconnect_bus(usbp) ((usbp)->otg->DCTL |= DCTL_SDIS)

/**
 * @brief   Returns the current frame number.
 *
 * @param[in] usbp      pointer to the @p USBDriver object
 * @return              The current frame number.
 *
 * @notapi
 */
#define usb_lld_get_frame_number(usbp)                                      \
  (((usbp)->otg->DSTS & DSTS_FNSOF_MASK) >> 8)

/**
 * @brief   Start of host wake-up procedure.
 *
 * @notapi
 */
#define usb_lld_wakeup_host(usbp)                                           \
  do {                                                                      \
    /* Turning clocks back on (may be required if coming out of suspend
       mode).*/                                                             \
    (usbp)->otg->PCGCCTL &= ~(PCGCCTL_STPPCLK | PCGCCTL_GATEHCLK);          \
    (usbp)->otg->DCTL |= DCTL_RWUSIG;                                       \
    /* Remote wakeup doesn't trigger the wakeup interrupt, therefore
       the SOF interrupt is used to detect resume of the bus.*/             \
    (usbp)->otg->GINTSTS = GINTSTS_SOF;                                     \
    (usbp)->otg->GINTMSK |= GINTMSK_SOFM;                                   \
    osalThreadSleepMilliseconds(ING916_USB_HOST_WAKEUP_DURATION);           \
    (usbp)->otg->DCTL &= ~DCTL_RWUSIG;                                      \
  } while (false)

/*===========================================================================*/
/* External declarations.                                                    */
/*===========================================================================*/

#if (defined(ING916_USB_TRACE) && (ING916_USB_TRACE == TRUE)) || defined(__DOXYGEN__)
/**
 * @brief   One USB debug trace entry (ING916_USB_TRACE builds).
 */
typedef struct {
  uint32_t  cycles;         /**< DWT cycle counter.*/
  uint16_t  ms;             /**< System time, low 16 bits.*/
  uint8_t   ev;             /**< 'R' reset (PCGCCTL, DSTS), 'E' enum done,
                                 'U' suspend, 'W' wake-up, 'F' SOF resume, 'S' SETUP, 'I' IN
                                 start, 'O'/'o' EP0 OUT done (busy/not),
                                 'T'/'t' IN/OUT stall (ep, caller).*/
  uint8_t   len;
  uint8_t   data[8];
} ing916_usb_trace_t;

extern ing916_usb_trace_t ing916_usb_trace[];
extern volatile uint32_t ing916_usb_trace_count;
#endif

#if (ING916_USB_USE_USB1 == TRUE) && !defined(__DOXYGEN__)
extern USBDriver USBD1;
#endif

#ifdef __cplusplus
extern "C" {
#endif
  void usb_lld_init(void);
  msg_t usb_lld_start(USBDriver *usbp);
  void usb_lld_stop(USBDriver *usbp);
  void usb_lld_reset(USBDriver *usbp);
  void usb_lld_set_address(USBDriver *usbp);
  void usb_lld_init_endpoint(USBDriver *usbp, usbep_t ep);
  void usb_lld_disable_endpoints(USBDriver *usbp);
  usbepstatus_t usb_lld_get_status_in(USBDriver *usbp, usbep_t ep);
  usbepstatus_t usb_lld_get_status_out(USBDriver *usbp, usbep_t ep);
  void usb_lld_read_setup(USBDriver *usbp, usbep_t ep, uint8_t *buf);
  void usb_lld_start_out(USBDriver *usbp, usbep_t ep);
  void usb_lld_start_in(USBDriver *usbp, usbep_t ep);
  void usb_lld_stall_out(USBDriver *usbp, usbep_t ep);
  void usb_lld_stall_in(USBDriver *usbp, usbep_t ep);
  void usb_lld_clear_out(USBDriver *usbp, usbep_t ep);
  void usb_lld_clear_in(USBDriver *usbp, usbep_t ep);
#ifdef __cplusplus
}
#endif

#endif /* HAL_USE_USB == TRUE */

#endif /* HAL_USB_LLD_H */

/** @} */
