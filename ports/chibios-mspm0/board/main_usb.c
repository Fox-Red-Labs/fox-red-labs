/*
 * Stage 2: ChibiOS USB CDC serial (hal_serial_usb over the new MUSB low-level driver) on the LP-MSPM0G5187. The device echoes every byte it receives
 * on the CDC serial port. The console UART (UC0, SD1, 115200) prints the USB events with the kernel tick count: reset, address, configured.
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

#define USBD1_DATA_REQUEST_EP           1
#define USBD1_DATA_AVAILABLE_EP         1
#define USBD1_INTERRUPT_REQUEST_EP      2

/* ---- descriptors ------------------------------------------------------------------------------------------------------------------- */
static const uint8_t vcom_device_descriptor_data[18] = {
  USB_DESC_DEVICE       (0x0110, 0x02, 0x00, 0x00, 0x40, 0xCAFE, 0x4CB2, 0x0200, 1, 2, 3, 1)
};
static const USBDescriptor vcom_device_descriptor = { sizeof vcom_device_descriptor_data, vcom_device_descriptor_data };

static const uint8_t vcom_configuration_descriptor_data[67] = {
  USB_DESC_CONFIGURATION(67, 0x02, 0x01, 0, 0xC0, 50),
  USB_DESC_INTERFACE    (0x00, 0x00, 0x01, 0x02, 0x02, 0x01, 0x00),
  USB_DESC_BYTE         (5), USB_DESC_BYTE(0x24), USB_DESC_BYTE(0x00), USB_DESC_BCD(0x0110),
  USB_DESC_BYTE         (5), USB_DESC_BYTE(0x24), USB_DESC_BYTE(0x01), USB_DESC_BYTE(0x00), USB_DESC_BYTE(0x01),
  USB_DESC_BYTE         (4), USB_DESC_BYTE(0x24), USB_DESC_BYTE(0x02), USB_DESC_BYTE(0x02),
  USB_DESC_BYTE         (5), USB_DESC_BYTE(0x24), USB_DESC_BYTE(0x06), USB_DESC_BYTE(0x00), USB_DESC_BYTE(0x01),
  USB_DESC_ENDPOINT     (USBD1_INTERRUPT_REQUEST_EP | 0x80, 0x03, 0x0008, 0xFF),
  USB_DESC_INTERFACE    (0x01, 0x00, 0x02, 0x0A, 0x00, 0x00, 0x00),
  USB_DESC_ENDPOINT     (USBD1_DATA_AVAILABLE_EP, 0x02, 0x0040, 0x00),
  USB_DESC_ENDPOINT     (USBD1_DATA_REQUEST_EP | 0x80, 0x02, 0x0040, 0x00)
};
static const USBDescriptor vcom_configuration_descriptor = { sizeof vcom_configuration_descriptor_data, vcom_configuration_descriptor_data };

static const uint8_t vcom_string0[] = { USB_DESC_BYTE(4), USB_DESC_BYTE(USB_DESCRIPTOR_STRING), USB_DESC_WORD(0x0409) };
static const uint8_t vcom_string1[] = {
  USB_DESC_BYTE(2 + 2 * 12), USB_DESC_BYTE(USB_DESCRIPTOR_STRING),
  'F',0,'o',0,'x',0,' ',0,'R',0,'e',0,'d',0,' ',0,'L',0,'a',0,'b',0,'s',0 };
static const uint8_t vcom_string2[] = {
  USB_DESC_BYTE(2 + 2 * 14), USB_DESC_BYTE(USB_DESCRIPTOR_STRING),
  'C',0,'h',0,'i',0,'b',0,'i',0,'O',0,'S',0,' ',0,'G',0,'5',0,'1',0,'8',0,'7',0,' ',0 };
static const uint8_t vcom_string3[] = {
  USB_DESC_BYTE(2 + 2 * 8), USB_DESC_BYTE(USB_DESCRIPTOR_STRING),
  'C',0,'H',0,'I',0,'B',0,'0',0,'0',0,'0',0,'1',0 };
static const USBDescriptor vcom_strings[] = {
  { sizeof vcom_string0, vcom_string0 }, { sizeof vcom_string1, vcom_string1 },
  { sizeof vcom_string2, vcom_string2 }, { sizeof vcom_string3, vcom_string3 }
};

static const USBDescriptor *get_descriptor(USBDriver *usbp, uint8_t dtype, uint8_t dindex, uint16_t lang) {
  (void)usbp; (void)lang;
  switch (dtype) {
  case USB_DESCRIPTOR_DEVICE: return &vcom_device_descriptor;
  case USB_DESCRIPTOR_CONFIGURATION: return &vcom_configuration_descriptor;
  case USB_DESCRIPTOR_STRING: if (dindex < 4) return &vcom_strings[dindex]; break;
  }
  return NULL;
}

/* ---- endpoints and events ---------------------------------------------------------------------------------------------------------- */
static USBInEndpointState ep1instate;
static USBOutEndpointState ep1outstate;
static const USBEndpointConfig ep1config = {
  USB_EP_MODE_TYPE_BULK, NULL, sduDataTransmitted, sduDataReceived, 0x0040, 0x0040, &ep1instate, &ep1outstate };
static USBInEndpointState ep2instate;
static const USBEndpointConfig ep2config = {
  USB_EP_MODE_TYPE_INTR, NULL, sduInterruptTransmitted, NULL, 0x0010, 0x0000, &ep2instate, NULL };

SerialUSBDriver SDU1;
volatile uint32_t ev_reset_tick, ev_addr_tick, ev_conf_tick;
volatile uint32_t ev_resets, ev_configs;

static void usb_event(USBDriver *usbp, usbevent_t event) {
  switch (event) {
  case USB_EVENT_ADDRESS:
    ev_addr_tick = chVTGetSystemTimeX();
    return;
  case USB_EVENT_CONFIGURED:
    ev_conf_tick = chVTGetSystemTimeX(); ev_configs++;
    chSysLockFromISR();
    usbInitEndpointI(usbp, USBD1_DATA_REQUEST_EP, &ep1config);
    usbInitEndpointI(usbp, USBD1_INTERRUPT_REQUEST_EP, &ep2config);
    sduConfigureHookI(&SDU1);
    chSysUnlockFromISR();
    return;
  case USB_EVENT_RESET:
    ev_reset_tick = chVTGetSystemTimeX(); ev_resets++;
    /* Falls through. */
  case USB_EVENT_UNCONFIGURED:
  case USB_EVENT_SUSPEND:
    chSysLockFromISR();
    sduSuspendHookI(&SDU1);
    chSysUnlockFromISR();
    return;
  case USB_EVENT_WAKEUP:
    chSysLockFromISR();
    sduWakeupHookI(&SDU1);
    chSysUnlockFromISR();
    return;
  case USB_EVENT_STALLED:
    return;
  }
}

static void sof_handler(USBDriver *usbp) {
  (void)usbp;
  osalSysLockFromISR();
  sduSOFHookI(&SDU1);
  osalSysUnlockFromISR();
}

static bool requests_hook(USBDriver *usbp) { return sduRequestsHook(usbp); }

static const USBConfig usbcfg = { usb_event, get_descriptor, requests_hook, sof_handler };
static const SerialUSBConfig serusbcfg = { &USBD1, USBD1_DATA_REQUEST_EP, USBD1_DATA_AVAILABLE_EP, USBD1_INTERRUPT_REQUEST_EP };
static const SerialConfig sdcfg = { 115200 };

static THD_WORKING_AREA(waEcho, 384);
static THD_FUNCTION(Echo, arg) {
  static uint8_t buf[128];
  (void)arg;
  chRegSetThreadName("echo");
  while (true) {
    size_t n = chnReadTimeout(&SDU1, buf, sizeof buf, TIME_MS2I(50));
    if (n > 0U) { chnWrite(&SDU1, buf, n); }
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
  chprintf(out, "\r\n\r\nCHIBIOS USB BOOT kernel=%s hal=%s cpu_hz=%u\r\n", CH_KERNEL_VERSION, CH_HAL_VERSION, (unsigned)MSPM0_CPUCLK_HZ);

  sduObjectInit(&SDU1);
  sduStart(&SDU1, &serusbcfg);
  usbDisconnectBus(serusbcfg.usbp);
  chThdSleepMilliseconds(100);
  usbStart(serusbcfg.usbp, &usbcfg);
  usbConnectBus(serusbcfg.usbp);
  chprintf(out, "USB CONNECT tick=%u\r\n", (unsigned)chVTGetSystemTimeX());
  chThdCreateStatic(waEcho, sizeof waEcho, NORMALPRIO, Echo, NULL);

  last = chVTGetSystemTimeX();
  while (true) {
    if (ev_configs != seen_cfg) {
      seen_cfg = ev_configs;
      chprintf(out, "USB CONFIGURED resets=%u reset_tick=%u address_tick=%u configured_tick=%u\r\n",
               (unsigned)ev_resets, (unsigned)ev_reset_tick, (unsigned)ev_addr_tick, (unsigned)ev_conf_tick);
    }
    if (chVTTimeElapsedSinceX(last) >= TIME_S2I(10)) {
      last += TIME_S2I(10);
      chprintf(out, "IDLE ticks=%u\r\n", (unsigned)chVTGetSystemTimeX());
    }
    chThdSleepMilliseconds(20);
  }
}
