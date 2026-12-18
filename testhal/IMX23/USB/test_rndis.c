#include <assert.h>
#include <string.h>

#include "../../../os/various/devices_lib/usb_net/usb_rndis.c"

static size_t tx_size;
static unsigned received;
static uint8_t received_frame[USB_RNDIS_MAX_FRAME];

void osalSysLock(void) {}
void osalSysUnlock(void) {}
void osalSysLockFromISR(void) {}
void osalSysUnlockFromISR(void) {}
void usbStartTransmitI(USBDriver *p, usbep_t ep, const uint8_t *buf, size_t n) {
  (void)p; (void)ep; (void)buf; tx_size = n;
}
void usbStartReceiveI(USBDriver *p, usbep_t ep, uint8_t *buf, size_t n) {
  (void)p; (void)ep; (void)buf; (void)n;
}
void usbInitEndpointI(USBDriver *p, usbep_t ep, const USBEndpointConfig *cfg) {
  p->epc[ep] = cfg;
}
int usbStart(USBDriver *p, const USBConfig *cfg) { (void)p; (void)cfg; return 0; }
void usbConnectBus(USBDriver *p) { (void)p; }

#if USB_RNDIS_USE_SERIAL
static unsigned serial_requests, serial_configured, serial_suspended;
static unsigned serial_wakeup, serial_sof;
void sduObjectInit(SerialUSBDriver *p) { (void)p; }
int sduStart(SerialUSBDriver *p, const SerialUSBConfig *cfg) {
  (void)p;
  assert(cfg->bulk_in == 3U && cfg->bulk_out == 3U && cfg->int_in == 4U);
  return 0;
}
void sduStop(SerialUSBDriver *p) { (void)p; }
bool sduRequestsHook(USBDriver *p) { (void)p; serial_requests++; return true; }
void sduConfigureHookI(SerialUSBDriver *p) { (void)p; serial_configured++; }
void sduSuspendHookI(SerialUSBDriver *p) { (void)p; serial_suspended++; }
void sduWakeupHookI(SerialUSBDriver *p) { (void)p; serial_wakeup++; }
void sduSOFHookI(SerialUSBDriver *p) { (void)p; serial_sof++; }
void sduDataTransmitted(USBDriver *p, usbep_t ep) { (void)p; (void)ep; }
void sduDataReceived(USBDriver *p, usbep_t ep) { (void)p; (void)ep; }
void sduInterruptTransmitted(USBDriver *p, usbep_t ep) { (void)p; (void)ep; }
#endif

static void frame_cb(const uint8_t *frame, uint16_t len, void *arg) {
  (void)arg;
  received = len;
  memcpy(received_frame, frame, len);
}

int main(void) {
  USBDriver driver = {0};
  usb_rndis_t dev;
  uint8_t mac[6] = {2, 1, 2, 3, 4, 5};
  uint8_t msg[64] = {0};
  uint8_t short_frame[14] = {0};
  uint8_t boundary_frame[468] = {0};

  usb_rndis_init(&dev, &driver, mac, frame_cb, NULL);
  assert(usb_rndis_start(&dev));
  driver.state = USB_ACTIVE;
  event_cb(&driver, USB_EVENT_CONFIGURED);
#if USB_RNDIS_USE_SERIAL
  assert(serial_configured == 1U && driver.epc[3] && driver.epc[4]);
  assert(sizeof(config_desc_data) == 141U && config_desc_data[2] == 141U);
  assert(config_desc_data[4] == 4U);
  for (size_t i = 0; i < sizeof(config_desc_data);) {
    size_t len = config_desc_data[i];
    assert(len >= 2U && len <= sizeof(config_desc_data) - i);
    i += len;
  }
  driver.setup[0] = 0xa1U;
  driver.setup[1] = CDC_GET_LINE_CODING;
  driver.setup[4] = 2U;
  driver.setup[6] = 7U;
  assert(requests_hook(&driver) && serial_requests == 1U);
  driver.setup[4] = 3U;
  assert(!requests_hook(&driver) && serial_requests == 1U);
  driver.setup[4] = 2U;
  driver.setup[6] = 0U;
  assert(!requests_hook(&driver) && serial_requests == 1U);
  driver.setup[0] = 0x21U;
  driver.setup[1] = CDC_SET_CONTROL_LINE_STATE;
  driver.setup[2] = 1U;
  assert(requests_hook(&driver) && usb_rndis_serial_epoch() == 0U);
  driver.setup[2] = 0U;
  assert(requests_hook(&driver) && usb_rndis_serial_epoch() == 1U);
  assert(usb_rndis_serial_bus_epoch() == 0U);
  event_cb(&driver, USB_EVENT_SUSPEND);
  assert(usb_rndis_serial_epoch() == 2U);
  assert(usb_rndis_serial_bus_epoch() == 1U);
  memset(driver.setup, 0, sizeof(driver.setup));
#endif
  driver.setup[0] = 0xa1U;
  driver.setup[1] = CDC_GET_ENCAPSULATED_RESPONSE;
  assert(requests_hook(&driver) && driver.ep0n == 1U &&
         driver.ep0next[0] == 0U);
  assert(str1_data[0] == sizeof(str1_data));
  assert(str2_data[0] == sizeof(str2_data));
  put_le32(msg, RNDIS_INIT_MSG);
  put_le32(msg + 4, 24U);
  put_le32(msg + 8, 42U);
  rndis_handle_msg(msg, 24U);
  assert(rndis_resp_len == 52U && get_le32(rndis_resp + 8) == 42U);
  assert(get_le32(rndis_resp + 24) == 1U && get_le32(rndis_resp + 28) == 0U);
  assert(!usb_rndis_link_up(&dev));

  memset(msg, 0, sizeof(msg));
  put_le32(msg, RNDIS_QUERY_MSG);
  put_le32(msg + 4, 28U);
  put_le32(msg + 8, 43U);
  put_le32(msg + 12, OID_802_3_CURRENT_ADDRESS);
  rndis_handle_msg(msg, 28U);
  assert(rndis_resp_len == 30U && get_le32(rndis_resp + 20) == 16U);
  assert(memcmp(rndis_resp + 24U, mac, 6U) == 0);
  put_le32(msg + 12, 0xdeadbeefU);
  rndis_handle_msg(msg, 28U);
  assert(rndis_resp_len == 24U);
  assert(get_le32(rndis_resp + 12) == RNDIS_STATUS_NOT_SUPPORTED);

  put_le32(msg, RNDIS_SET_MSG);
  put_le32(msg + 4, 32U);
  put_le32(msg + 12, OID_GEN_CURRENT_PACKET_FILTER);
  put_le32(msg + 16, 4U);
  put_le32(msg + 20, 20U);
  put_le32(msg + 28, 1U);
  rndis_handle_msg(msg, 32U);
  assert(rndis_resp_len == 16U && usb_rndis_link_up(&dev));
  put_le32(msg + 20, 0xffffffffU);
  rndis_handle_msg(msg, 32U);
  assert(get_le32(rndis_resp + 12) == RNDIS_STATUS_INVALID_DATA);
  put_le32(msg + 4, 33U);
  rndis_resp_len = 0U;
  rndis_handle_msg(msg, 32U);
  assert(rndis_resp_len == 0U);

  assert(usb_rndis_send(&dev, short_frame, sizeof(short_frame)));
  assert(tx_size == 104U && get_le32(dev.tx_buf + 8) == 36U);
  assert(memcmp(dev.tx_buf + 44U, short_frame, sizeof(short_frame)) == 0);
  for (size_t i = 58U; i < 104U; i++) assert(dev.tx_buf[i] == 0U);

  memcpy(dev.rx_buf, dev.tx_buf, 104U);
  ep1_out_state.rxcnt = 104U;
  ep1_out_cb(&driver, 1U);
  assert(received == 60U && memcmp(received_frame, short_frame, 14U) == 0);
  put_le32(dev.rx_buf + 8, 0xffffffffU);
  received = 0U;
  ep1_out_cb(&driver, 1U);
  assert(received == 0U);

  ep1_in_cb(&driver, 1U);
  assert(usb_rndis_send(&dev, boundary_frame, sizeof(boundary_frame)));
  assert(tx_size == 513U && get_le32(dev.tx_buf + 4) == 513U);
  assert(dev.tx_buf[512] == 0U);

  memset(msg, 0, sizeof(msg));
  put_le32(msg, RNDIS_RESET_MSG);
  put_le32(msg + 4, 12U);
  rndis_handle_msg(msg, 12U);
  assert(rndis_resp_len == 16U && get_le32(rndis_resp + 8) == 0U);
  assert(get_le32(rndis_resp + 12) == 1U && !usb_rndis_link_up(&dev));
#if USB_RNDIS_USE_SERIAL
  event_cb(&driver, USB_EVENT_RESET);
  assert(serial_suspended == 1U && !dev.configured);
  assert(usb_rndis_serial_epoch() == 3U);
  assert(usb_rndis_serial_bus_epoch() == 2U);
  event_cb(&driver, USB_EVENT_CONFIGURED);
  assert(serial_configured == 2U && dev.configured);
  event_cb(&driver, USB_EVENT_UNCONFIGURED);
  assert(serial_suspended == 2U && !dev.configured);
  event_cb(&driver, USB_EVENT_CONFIGURED);
  assert(serial_configured == 3U && dev.configured);

  assert(usb_rndis_serial_acquireI());
  assert(!usb_rndis_serial_acquireI());
  assert(serial_suspended == 3U);
  sof_cb(&driver);
  assert(serial_sof == 0U);
  event_cb(&driver, USB_EVENT_RESET);
  event_cb(&driver, USB_EVENT_CONFIGURED);
  assert(serial_configured == 3U && dev.configured);
  assert(usb_rndis_serial_releaseI(false, true));
  assert(serial_configured == 4U);
  assert(!usb_rndis_serial_releaseI(true, true));
  sof_cb(&driver);
  assert(serial_sof == 1U);

  assert(usb_rndis_serial_acquireI());
  assert(usb_rndis_serial_releaseI(false, true));
  assert(serial_wakeup == 1U && serial_configured == 4U);

  assert(usb_rndis_serial_acquireI());
  assert(usb_rndis_serial_releaseI(true, false));
  assert(serial_configured == 4U);
  event_cb(&driver, USB_EVENT_UNCONFIGURED);
  assert(!usb_rndis_serial_acquireI());
#endif
  return 0;
}
