/*
 * Stage 3 step (not QMK): a ChibiOS USB HID device on the new MUSB low-level driver. It sends boot-keyboard-format reports (8 bytes: modifier, 0, six key codes)
 * that type a fixed string by itself, over and over, on the interrupt IN endpoint 1. The report descriptor uses a vendor usage page so that the Mac does not type the
 * string into its own windows. The console UART (UC0, SD1, 115200) prints the USB events with the kernel tick count: reset, address, configured.
 * Written for this port (Apache-2.0 header style of the ChibiOS demos; the descriptors follow the ChibiOS USB_CDC demo).
 */
#include <string.h>
#include "ch.h"
#include "hal.h"
#include "chprintf.h"
#include <ti/driverlib/driverlib.h>
#include "ti_msp_dl_config.h"

#define PROCESS_STACK_SIZE 2048U
#define PSS_STR "2048"
uint8_t ch_process_stack[PROCESS_STACK_SIZE] __attribute__((aligned(8)));
int ch_main(void);
__attribute__((naked)) int main(void) {
  __asm volatile(
      "ldr   r0, =ch_process_stack + " PSS_STR "\n"
      "msr   psp, r0                    \n"
      "movs  r0, #2                     \n"
      "msr   control, r0                \n"
      "isb                              \n"
      "b     ch_main                    \n");
}

#define HID_EP 1

static const uint8_t hid_report[] = {
  0x06, 0x00, 0xFF,       /* usage page: vendor 0xFF00 */
  0x09, 0x01,             /* usage 1 */
  0xA1, 0x01,             /* collection application */
  0x15, 0x00, 0x26, 0xFF, 0x00, 0x75, 0x08, 0x95, 0x08, 0x09, 0x02, 0x81, 0x02,   /* input: 8 bytes, the layout of a boot keyboard report */
  0xC0
};
static const USBDescriptor hid_report_desc = { sizeof hid_report, hid_report };

static const uint8_t device_descriptor_data[18] = {
  USB_DESC_DEVICE(0x0110, 0x00, 0x00, 0x00, 0x40, 0xCAFE, 0x4CB3, 0x0200, 1, 2, 3, 1)
};
static const USBDescriptor device_descriptor = { sizeof device_descriptor_data, device_descriptor_data };
static const uint8_t configuration_descriptor_data[34] = {
  USB_DESC_CONFIGURATION(34, 0x01, 0x01, 0, 0xC0, 50),
  USB_DESC_INTERFACE(0x00, 0x00, 0x01, 0x03, 0x00, 0x00, 0x00),
  USB_DESC_BYTE(9), USB_DESC_BYTE(0x21), USB_DESC_BCD(0x0111), USB_DESC_BYTE(0), USB_DESC_BYTE(1), USB_DESC_BYTE(0x22), USB_DESC_WORD(sizeof hid_report),
  USB_DESC_ENDPOINT(HID_EP | 0x80, 0x03, 0x0008, 0x01)
};
static const USBDescriptor configuration_descriptor = { sizeof configuration_descriptor_data, configuration_descriptor_data };
static const uint8_t string0[] = { USB_DESC_BYTE(4), USB_DESC_BYTE(USB_DESCRIPTOR_STRING), USB_DESC_WORD(0x0409) };
static const uint8_t string1[] = { USB_DESC_BYTE(2 + 2 * 12), USB_DESC_BYTE(USB_DESCRIPTOR_STRING),
  'F',0,'o',0,'x',0,' ',0,'R',0,'e',0,'d',0,' ',0,'L',0,'a',0,'b',0,'s',0 };
static const uint8_t string2[] = { USB_DESC_BYTE(2 + 2 * 12), USB_DESC_BYTE(USB_DESCRIPTOR_STRING),
  'C',0,'h',0,'i',0,'b',0,'i',0,'O',0,'S',0,' ',0,'H',0,'I',0,'D',0,' ',0 };
static const uint8_t string3[] = { USB_DESC_BYTE(2 + 2 * 8), USB_DESC_BYTE(USB_DESCRIPTOR_STRING),
  'H',0,'I',0,'D',0,'0',0,'0',0,'0',0,'1',0,' ',0 };
static const USBDescriptor strings[] = {
  { sizeof string0, string0 }, { sizeof string1, string1 }, { sizeof string2, string2 }, { sizeof string3, string3 } };

static const USBDescriptor *get_descriptor(USBDriver *usbp, uint8_t dtype, uint8_t dindex, uint16_t lang) {
  (void)usbp; (void)lang; (void)dindex;
  switch (dtype) {
  case USB_DESCRIPTOR_DEVICE: return &device_descriptor;
  case USB_DESCRIPTOR_CONFIGURATION: return &configuration_descriptor;
  case USB_DESCRIPTOR_STRING: if (dindex < 4) return &strings[dindex]; break;
  case 0x22: return &hid_report_desc;
  }
  return NULL;
}

/* The string the device types, as HID usage codes: letters 4..29, digits 30..39 (1..9, 0), minus 45, enter 40. */
static const char text[] = "FOXRED-G5187-QMK-TEST";
static uint8_t usage_of(char c, uint8_t *mod) {
  *mod = 0;
  if (c >= 'A' && c <= 'Z') { *mod = 0x02; return (uint8_t)(4 + c - 'A'); }
  if (c >= 'a' && c <= 'z') { return (uint8_t)(4 + c - 'a'); }
  if (c >= '1' && c <= '9') { return (uint8_t)(30 + c - '1'); }
  if (c == '0') { return 39; }
  if (c == '-') { return 45; }
  return 0;
}

static binary_semaphore_t in_done;
static volatile uint32_t ev_configs, ev_resets, ev_conf_tick;
static volatile bool configured;
static USBInEndpointState ep1instate;
static void hid_in(USBDriver *usbp, usbep_t ep) { (void)usbp; (void)ep; osalSysLockFromISR(); chBSemSignalI(&in_done); osalSysUnlockFromISR(); }
static const USBEndpointConfig ep1config = { USB_EP_MODE_TYPE_INTR, NULL, hid_in, NULL, 0x0008, 0x0000, &ep1instate, NULL };

static void usb_event(USBDriver *usbp, usbevent_t event) {
  switch (event) {
  case USB_EVENT_CONFIGURED:
    chSysLockFromISR();
    usbInitEndpointI(usbp, HID_EP, &ep1config);
    configured = true; ev_configs++; ev_conf_tick = chVTGetSystemTimeX();
    chSysUnlockFromISR();
    return;
  case USB_EVENT_RESET:
    ev_resets++;
    /* Falls through. */
  case USB_EVENT_UNCONFIGURED:
  case USB_EVENT_SUSPEND:
    configured = false;
    return;
  default:
    return;
  }
}

static bool requests_hook(USBDriver *usbp) {
  if ((usbp->setup[0] & USB_RTYPE_TYPE_MASK) == USB_RTYPE_TYPE_CLASS) {
    switch (usbp->setup[1]) {
    case 0x0A:     /* SET_IDLE */
    case 0x0B:     /* SET_PROTOCOL */
      usbSetupTransfer(usbp, NULL, 0, NULL);
      return true;
    default:
      return false;
    }
  }
  return false;
}

static const USBConfig usbcfg = { usb_event, get_descriptor, requests_hook, NULL };
static const SerialConfig sdcfg = { 115200 };

static uint8_t report[8];
static bool send_report(uint8_t mod, uint8_t key) {
  report[0] = mod; report[1] = 0; report[2] = key; memset(&report[3], 0, 5);
  osalSysLock();
  if (!configured) { osalSysUnlock(); return false; }
  usbStartTransmitI(&USBD1, HID_EP, report, sizeof report);
  osalSysUnlock();
  return chBSemWaitTimeout(&in_done, TIME_MS2I(500)) == MSG_OK;
}

static THD_WORKING_AREA(waTyper, 384);
static THD_FUNCTION(Typer, arg) {
  (void)arg;
  chRegSetThreadName("typer");
  while (true) {
    size_t i;
    if (!configured) { chThdSleepMilliseconds(20); continue; }
    chThdSleepMilliseconds(500);
    for (i = 0; i < sizeof text - 1U && configured; i++) {
      uint8_t mod, key = usage_of(text[i], &mod);
      if (!send_report(mod, key)) break;          /* key down */
      chThdSleepMilliseconds(3);
      if (!send_report(0, 0)) break;              /* key up */
      chThdSleepMilliseconds(3);
    }
    if (configured && send_report(0, 40)) { send_report(0, 0); }   /* enter ends the string */
    chThdSleepMilliseconds(300);
  }
}

int ch_main(void) {
  BaseSequentialStream *out = (BaseSequentialStream *)&SD1;
  systime_t last;
  uint32_t seen_cfg = 0;

  __disable_irq();
  SYSCFG_DL_init();
  halInit();
  chSysInit();
  sdStart(&SD1, &sdcfg);
  chprintf(out, "\r\n\r\nCHIBIOS HID BOOT kernel=%s hal=%s cpu_hz=%u\r\n", CH_KERNEL_VERSION, CH_HAL_VERSION, (unsigned)MSPM0_CPUCLK_HZ);

  chBSemObjectInit(&in_done, true);
  usbDisconnectBus(&USBD1);
  chThdSleepMilliseconds(100);
  usbStart(&USBD1, &usbcfg);
  usbConnectBus(&USBD1);
  chprintf(out, "USB CONNECT tick=%u\r\n", (unsigned)chVTGetSystemTimeX());
  chThdCreateStatic(waTyper, sizeof waTyper, NORMALPRIO, Typer, NULL);

  last = chVTGetSystemTimeX();
  while (true) {
    if (ev_configs != seen_cfg) {
      seen_cfg = ev_configs;
      chprintf(out, "USB CONFIGURED resets=%u configured_tick=%u\r\n", (unsigned)ev_resets, (unsigned)ev_conf_tick);
    }
    if (chVTTimeElapsedSinceX(last) >= TIME_S2I(10)) {
      last += TIME_S2I(10);
      chprintf(out, "IDLE ticks=%u\r\n", (unsigned)chVTGetSystemTimeX());
    }
    chThdSleepMilliseconds(20);
  }
}
