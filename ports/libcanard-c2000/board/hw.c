/*
 * Hardware layer for libcanard on the LAUNCHXL-F2800137 (TMS320F2800137, C28x, 120 MHz).
 *   SCI-A on GPIO28 (RX) and GPIO29 (TX) at 115200 8N1: the on-board XDS110 carries it to the Mac as a serial port. Polled, no interrupts.
 *   CPU Timer 1 runs free over 32 bits: the time base.
 *   DCAN (CANA): internal loopback with silent mode. No CAN pin is muxed, so nothing is driven and no transceiver is involved.
 *     Mailboxes 1..23 are a receive FIFO block for extended identifiers (accept every one), mailbox 24 closes the block, mailbox 32 transmits.
 *     The driver follows ports/canopennode-c2000/board/hw.c, changed from 11-bit to 29-bit identifiers.
 */
#include <string.h>
#include "driverlib.h"
#include "device.h"
#include "hw.h"

#define RX_FIRST 1U
#define RX_LAST  24U
#define TX_OBJ   32U

extern uint16_t RamfuncsLoadStart, RamfuncsLoadSize, RamfuncsRunStart;

void hw_putc(int c)
{
    while (SCI_getTxFIFOStatus(SCIA_BASE) == SCI_FIFO_TX16) {}
    SCI_writeCharNonBlocking(SCIA_BASE, (uint16_t)c);
}
unsigned long hw_cycles(void) { return 0xFFFFFFFFUL - CPUTimer_getTimerCount(CPUTIMER1_BASE); }
void hw_led(int on) { GPIO_writePin(20, on ? 1 : 0); }

void hw_init(void)
{
    /* flash build: .TI.ramfunc (Flash_initModule and friends) must be in RAM before Device_init calls it */
    memcpy(&RamfuncsRunStart, &RamfuncsLoadStart, (size_t)&RamfuncsLoadSize);
    Device_init();
    Device_initGPIO();
    GPIO_setPinConfig(GPIO_28_SCIA_RX);
    GPIO_setPinConfig(GPIO_29_SCIA_TX);
    GPIO_setDirectionMode(28, GPIO_DIR_MODE_IN);
    GPIO_setDirectionMode(29, GPIO_DIR_MODE_OUT);
    GPIO_setDirectionMode(20, GPIO_DIR_MODE_OUT);
    SCI_performSoftwareReset(SCIA_BASE);
    SCI_setConfig(SCIA_BASE, DEVICE_LSPCLK_FREQ, 115200, (SCI_CONFIG_WLEN_8 | SCI_CONFIG_STOP_ONE | SCI_CONFIG_PAR_NONE));
    SCI_enableFIFO(SCIA_BASE);
    SCI_resetRxFIFO(SCIA_BASE);
    SCI_resetTxFIFO(SCIA_BASE);
    SCI_enableModule(SCIA_BASE);
    SCI_resetChannels(SCIA_BASE);
    CPUTimer_stopTimer(CPUTIMER1_BASE);
    CPUTimer_setPeriod(CPUTIMER1_BASE, 0xFFFFFFFFUL);
    CPUTimer_setPreScaler(CPUTIMER1_BASE, 0);
    CPUTimer_reloadTimerCounter(CPUTIMER1_BASE);
    CPUTimer_setEmulationMode(CPUTIMER1_BASE, CPUTIMER_EMULATIONMODE_RUNFREE);
    CPUTimer_startTimer(CPUTIMER1_BASE);
}

int hw_can_init(unsigned long bps)
{
    uint32_t i;
    CAN_initModule(CANA_BASE);
    CAN_setBitRate(CANA_BASE, DEVICE_SYSCLK_FREQ, bps, 20);
    CAN_disableAllMessageObjects(CANA_BASE);
    CAN_enableTestMode(CANA_BASE, CAN_TEST_LBACK | CAN_TEST_SILENT);
    for (i = RX_FIRST; i <= RX_LAST; i++)
        CAN_setupMessageObject(CANA_BASE, i, 0U, CAN_MSG_FRAME_EXT, CAN_MSG_OBJ_TYPE_RX, 0U,
                               CAN_MSG_OBJ_USE_ID_FILTER | CAN_MSG_OBJ_USE_EXT_FILTER | ((i < RX_LAST) ? CAN_MSG_OBJ_FIFO : 0U), 8U);
    CAN_startModule(CANA_BASE);
    return 0;
}

int hw_can_tx_free(void)
{
    return (CAN_getTxRequests(CANA_BASE) & (1UL << (TX_OBJ - 1U))) == 0UL;
}

void hw_can_send(unsigned long id, unsigned dlc, const unsigned char *data)
{
    uint16_t buf[8];
    unsigned i;
    for (i = 0; i < 8U; i++) buf[i] = (i < dlc) ? (uint16_t)(data[i] & 0xFFU) : 0U;
    CAN_setupMessageObject(CANA_BASE, TX_OBJ, (uint32_t)id, CAN_MSG_FRAME_EXT, CAN_MSG_OBJ_TYPE_TX, 0U, CAN_MSG_OBJ_NO_FLAGS, (uint16_t)dlc);
    CAN_sendMessage(CANA_BASE, TX_OBJ, (uint16_t)dlc, buf);
    /* the request is latched when the interface command finishes; until then TXRQ still reads 'free' */
    while ((HWREGH(CANA_BASE + CAN_O_IF1CMD) & CAN_IF1CMD_BUSY) == CAN_IF1CMD_BUSY) {}
}

int hw_can_pending(void)
{
    return (CAN_getNewDataFlags(CANA_BASE) & ((1UL << RX_LAST) - 1UL)) != 0UL;
}

int hw_can_recv(unsigned long *id, unsigned *dlc, unsigned char *data)
{
    uint32_t nd = CAN_getNewDataFlags(CANA_BASE) & ((1UL << RX_LAST) - 1UL);
    uint32_t obj, mid;
    uint16_t buf[8];
    CAN_MsgFrameType ft;
    unsigned i, n;
    if (nd == 0UL) return 0;
    for (obj = RX_FIRST; obj <= RX_LAST; obj++) if (nd & (1UL << (obj - 1U))) break;
    if (!CAN_readMessageWithID(CANA_BASE, obj, &ft, &mid, buf)) return 0;
    n = HWREGH(CANA_BASE + CAN_O_IF2MCTL) & CAN_IF2MCTL_DLC_M;
    if (n > 8U) n = 8U;
    for (i = 0; i < n; i++) data[i] = (unsigned char)(buf[i] & 0xFFU);
    *id = mid; *dlc = n;
    return 1;
}

unsigned long hw_can_status(void) { return (unsigned long)HWREG_BP(CANA_BASE + CAN_O_ES); }
