#ifndef TEST_USB_HAL_H
#define TEST_USB_HAL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef unsigned usbep_t;
typedef unsigned usbevent_t;
typedef struct USBDriver USBDriver;
typedef struct { size_t rxcnt; } USBOutEndpointState;
typedef struct { int unused; } USBInEndpointState;
typedef struct {
  unsigned ep_mode;
  void (*setup_cb)(USBDriver *, usbep_t);
  void (*in_cb)(USBDriver *, usbep_t);
  void (*out_cb)(USBDriver *, usbep_t);
  size_t in_maxsize, out_maxsize;
  USBInEndpointState *in_state;
  USBOutEndpointState *out_state;
  unsigned ep_buffers;
  uint8_t *setup_buf;
} USBEndpointConfig;
typedef struct { size_t ud_size; const uint8_t *ud_string; } USBDescriptor;
typedef struct {
  void (*event_cb)(USBDriver *, usbevent_t);
  const USBDescriptor *(*get_descriptor_cb)(USBDriver *, uint8_t, uint8_t,
                                             uint16_t);
  bool (*requests_hook_cb)(USBDriver *);
  void (*sof_cb)(USBDriver *);
} USBConfig;
struct USBDriver {
  unsigned state;
  uint8_t setup[8];
  const USBEndpointConfig *epc[5];
  uint16_t transmitting;
  uint8_t *ep0next;
  size_t ep0n;
  void (*ep0endcb)(USBDriver *);
};

#define USB_DESCRIPTOR_DEVICE 1U
#define USB_DESCRIPTOR_CONFIGURATION 2U
#define USB_DESCRIPTOR_STRING 3U
#define USB_DESCRIPTOR_INTERFACE 4U
#define USB_DESCRIPTOR_ENDPOINT 5U
#define USB_RTYPE_TYPE_MASK 0x60U
#define USB_RTYPE_TYPE_CLASS 0x20U
#define USB_RTYPE_RECIPIENT_MASK 0x1fU
#define USB_RTYPE_RECIPIENT_INTERFACE 1U
#define USB_EP_MODE_TYPE_BULK 2U
#define USB_EP_MODE_TYPE_INTR 3U
#define USB_EVENT_CONFIGURED 1U
#define USB_EVENT_UNCONFIGURED 2U
#define USB_EVENT_RESET 3U
#define USB_EVENT_SUSPEND 4U
#define USB_ACTIVE 1U
#define HAL_RET_SUCCESS 0
#if USB_RNDIS_USE_SERIAL
typedef struct { int unused; } SerialUSBDriver;
typedef struct {
  USBDriver *usbp;
  usbep_t bulk_in, bulk_out, int_in;
} SerialUSBConfig;
#define CDC_GET_LINE_CODING 0x21U
#define CDC_SET_LINE_CODING 0x20U
#define CDC_SET_CONTROL_LINE_STATE 0x22U
void sduObjectInit(SerialUSBDriver *);
int sduStart(SerialUSBDriver *, const SerialUSBConfig *);
void sduStop(SerialUSBDriver *);
bool sduRequestsHook(USBDriver *);
void sduConfigureHookI(SerialUSBDriver *);
void sduSuspendHookI(SerialUSBDriver *);
void sduWakeupHookI(SerialUSBDriver *);
void sduSOFHookI(SerialUSBDriver *);
void sduDataTransmitted(USBDriver *, usbep_t);
void sduDataReceived(USBDriver *, usbep_t);
void sduInterruptTransmitted(USBDriver *, usbep_t);
#endif
#define usbGetTransmitStatusI(p, ep) (((p)->transmitting & (1U << (ep))) != 0U)
#define usbGetDriverStateI(p) ((p)->state)
#define usbGetReceiveTransactionSizeX(p, ep) ((p)->epc[ep]->out_state->rxcnt)
#define usbSetupTransfer(p, buf, n, cb) do { \
  (p)->ep0next = (buf); (p)->ep0n = (n); (p)->ep0endcb = (cb); \
} while (0)

void osalSysLock(void);
void osalSysUnlock(void);
void osalSysLockFromISR(void);
void osalSysUnlockFromISR(void);
void usbStartTransmitI(USBDriver *, usbep_t, const uint8_t *, size_t);
void usbStartReceiveI(USBDriver *, usbep_t, uint8_t *, size_t);
void usbInitEndpointI(USBDriver *, usbep_t, const USBEndpointConfig *);
int usbStart(USBDriver *, const USBConfig *);
void usbConnectBus(USBDriver *);

#endif
