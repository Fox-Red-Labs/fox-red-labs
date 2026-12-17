/* micro-ROS node on the LP-AM13E230: bare metal, rclc, XRCE-DDS custom serial transport on UC4 (the probe's serial port), 921600 baud.
 *   publishes  am13/counter   std_msgs/Int32            10 Hz (counts from 0 at each start)
 *   publishes  am13/temp      sensor_msgs/Temperature   1 Hz  (SYNTHETIC value, no sensor read: 25.0 + 0.1 * (counter % 50))
 *   publishes  am13/boot_ms   std_msgs/Int32            1 Hz  (ms from reset to the agent session being ready)
 *   subscribes am13/echo_in   std_msgs/Int32  -> republishes the same value on am13/echo_out
 *   subscribes am13/reset     std_msgs/Int32  -> any value restarts the chip (NVIC system reset), used to time reset to session
 *   service    am13/add_two_ints  example_interfaces/AddTwoInts
 * Time base: SysTick at 1 kHz from the 200 MHz CPU clock. The micro-ROS allocators are newlib-nano malloc over the heap in board/microros.ld. */
#include <stdint.h>
#include <string.h>
#include <time.h>
#include "device.h"
#include "ti_sdk_dl_config.h"
#include <rcl/rcl.h>
#include <rcl/error_handling.h>
#include <rclc/rclc.h>
#include <rclc/executor.h>
#include <std_msgs/msg/int32.h>
#include <sensor_msgs/msg/temperature.h>
#include <example_interfaces/srv/add_two_ints.h>
#include <rmw_microros/rmw_microros.h>
#include <uxr/client/transport.h>

#define CPU_HZ 200000000U
volatile uint32_t g_ms;
void SysTick_Handler(void) { g_ms++; }

/* newlib time hook used by rcutils and the XRCE client (millisecond tick plus SysTick for the sub-ms part) */
int clock_gettime(clockid_t id, struct timespec *tp)
{
    uint32_t ms, v;
    (void)id;
    do { ms = g_ms; v = SysTick->VAL; } while (ms != g_ms);
    uint64_t ns = (uint64_t)ms * 1000000ULL + (uint64_t)(CPU_HZ / 1000U - 1U - v) * (1000000000ULL / CPU_HZ);
    tp->tv_sec = (time_t)(ns / 1000000000ULL);
    tp->tv_nsec = (long)(ns % 1000000000ULL);
    return 0;
}

/* heap for malloc */
extern char end;                    /* start of heap, from the linker script */
extern char __StackTop;
#define STACK_BYTES 8192U
void *_sbrk(int incr)
{
    static char *brk;
    if (!brk) brk = &end;
    if ((uintptr_t)brk + (uintptr_t)incr > (uintptr_t)&__StackTop - STACK_BYTES) return (void *)-1;
    char *p = brk; brk += incr; return p;
}
size_t heap_used(void) { return (size_t)((char *)_sbrk(0) - &end); }

/* UART transport */
#define RXN 2048U
static volatile uint8_t rxbuf[RXN]; static volatile uint32_t rxh, rxt; volatile uint32_t g_rx_over, g_rx_err, g_rx_bytes, g_tx_bytes;
void UC4_IRQHandler(void)
{
    (void)DL_UART_getPendingInterrupt(UART_0_INST);
    while (!DL_UART_isRXFIFOEmpty(UART_0_INST)) {
        uint8_t b = DL_UART_receiveData(UART_0_INST);
        uint32_t n = (rxh + 1U) & (RXN - 1U);
        if (n != rxt) { rxbuf[rxh] = b; rxh = n; g_rx_bytes++; } else g_rx_over++;
    }
    uint32_t e = DL_UART_getRawInterruptStatus(UART_0_INST, DL_UART_INTERRUPT_OVERRUN_ERROR | DL_UART_INTERRUPT_BREAK_ERROR |
                  DL_UART_INTERRUPT_PARITY_ERROR | DL_UART_INTERRUPT_FRAMING_ERROR | DL_UART_INTERRUPT_NOISE_ERROR);
    if (e) { g_rx_err++; DL_UART_clearInterruptStatus(UART_0_INST, e); }
}
static bool t_open(struct uxrCustomTransport *t) { (void)t; return true; }
static bool t_close(struct uxrCustomTransport *t) { (void)t; return true; }
static size_t t_write(struct uxrCustomTransport *t, const uint8_t *b, size_t len, uint8_t *err)
{
    (void)t; (void)err;
    for (size_t i = 0; i < len; i++) { while (DL_UART_isTXFIFOFull(UART_0_INST)) {} DL_UART_transmitData(UART_0_INST, b[i]); }
    g_tx_bytes += (uint32_t)len;
    return len;
}
static size_t t_read(struct uxrCustomTransport *t, uint8_t *b, size_t len, int timeout, uint8_t *err)
{
    (void)t; (void)err;
    uint32_t start = g_ms; size_t n = 0;
    do {
        while (n < len && rxt != rxh) { b[n++] = rxbuf[rxt]; rxt = (rxt + 1U) & (RXN - 1U); }
        if (n) break;
    } while ((int32_t)(g_ms - start) < timeout);
    return n;
}

/* application */
static rcl_publisher_t pub_cnt, pub_tmp, pub_echo, pub_boot;
static rcl_subscription_t sub_echo, sub_reset;
static rcl_service_t srv;
static rcl_timer_t timer;
static rclc_support_t support; static rclc_executor_t exec; static rcl_allocator_t alloc;
static std_msgs__msg__Int32 m_cnt, m_echo_in, m_echo_out, m_reset, m_boot;
static sensor_msgs__msg__Temperature m_tmp;
static char frame[] = "am13";
static example_interfaces__srv__AddTwoInts_Request req; static example_interfaces__srv__AddTwoInts_Response res;
volatile uint32_t g_ready_ms, g_pub_err, g_ticks, g_echoes, g_calls, g_stage, g_heap_after_init;

static void fatal_reset(void) { NVIC_SystemReset(); }

static void on_timer(rcl_timer_t *tm, int64_t last)
{
    (void)last; if (!tm) return;
    if (rcl_publish(&pub_cnt, &m_cnt, NULL) != RCL_RET_OK) { if (++g_pub_err >= 5) fatal_reset(); } else g_pub_err = 0;
    if ((m_cnt.data % 10) == 0) {
        m_tmp.temperature = 25.0 + 0.1 * (double)(m_cnt.data % 50);
        m_tmp.header.stamp.sec = (int32_t)(g_ms / 1000U); m_tmp.header.stamp.nanosec = (g_ms % 1000U) * 1000000U;
        rcl_publish(&pub_tmp, &m_tmp, NULL);
        m_boot.data = (int32_t)g_ready_ms; rcl_publish(&pub_boot, &m_boot, NULL);
        DL_GPIO_togglePins(GPIO0, GPIO_LED_LED4_PIN);
    }
    m_cnt.data++; g_ticks++;
}
static void on_echo(const void *msg) { const std_msgs__msg__Int32 *m = msg; m_echo_out.data = m->data; rcl_publish(&pub_echo, &m_echo_out, NULL); g_echoes++; }
static void on_reset(const void *msg) { (void)msg; fatal_reset(); }
static void on_add(const void *rq, void *rs)
{
    const example_interfaces__srv__AddTwoInts_Request *a = rq; example_interfaces__srv__AddTwoInts_Response *r = rs;
    r->sum = a->a + a->b; g_calls++;
}

int main(void)
{
    Device_Init();
    SYSCFG_DL_init();
    SysTick->LOAD = CPU_HZ / 1000U - 1U; SysTick->VAL = 0U;
    SysTick->CTRL = SysTick_CTRL_CLKSOURCE_Msk | SysTick_CTRL_TICKINT_Msk | SysTick_CTRL_ENABLE_Msk;
    DL_UART_enableInterrupt(UART_0_INST, DL_UART_INTERRUPT_RX | DL_UART_INTERRUPT_LTOUT);
    NVIC_EnableIRQ(UART_0_INT);

    g_stage = 1;
    rmw_uros_set_custom_transport(true, NULL, t_open, t_close, t_write, t_read);
    alloc = rcl_get_default_allocator();
    while (rmw_uros_ping_agent(100, 1) != RMW_RET_OK) { DL_GPIO_togglePins(GPIO0, GPIO_LED_LED4_PIN); }
    g_stage = 2;
    rcl_init_options_t io = rcl_get_zero_initialized_init_options();
    rcl_init_options_init(&io, alloc);
    rmw_init_options_t *ro = rcl_init_options_get_rmw_init_options(&io);
    rmw_uros_options_set_client_key(0xA13E2300U, ro);
    if (rclc_support_init_with_options(&support, 0, NULL, &io, &alloc) != RCL_RET_OK) fatal_reset();
    rcl_node_t node;
    rclc_node_init_default(&node, "am13_node", "", &support);
    rclc_publisher_init_default(&pub_cnt, &node, ROSIDL_GET_MSG_TYPE_SUPPORT(std_msgs, msg, Int32), "am13/counter");
    rclc_publisher_init_default(&pub_tmp, &node, ROSIDL_GET_MSG_TYPE_SUPPORT(sensor_msgs, msg, Temperature), "am13/temp");
    rclc_publisher_init_default(&pub_echo, &node, ROSIDL_GET_MSG_TYPE_SUPPORT(std_msgs, msg, Int32), "am13/echo_out");
    rclc_publisher_init_default(&pub_boot, &node, ROSIDL_GET_MSG_TYPE_SUPPORT(std_msgs, msg, Int32), "am13/boot_ms");
    rclc_subscription_init_default(&sub_echo, &node, ROSIDL_GET_MSG_TYPE_SUPPORT(std_msgs, msg, Int32), "am13/echo_in");
    rclc_subscription_init_default(&sub_reset, &node, ROSIDL_GET_MSG_TYPE_SUPPORT(std_msgs, msg, Int32), "am13/reset");
    rclc_service_init_default(&srv, &node, ROSIDL_GET_SRV_TYPE_SUPPORT(example_interfaces, srv, AddTwoInts), "am13/add_two_ints");
    rclc_timer_init_default2(&timer, &support, RCL_MS_TO_NS(100), on_timer, true);
    rclc_executor_init(&exec, &support.context, 4, &alloc);
    rclc_executor_add_timer(&exec, &timer);
    rclc_executor_add_subscription(&exec, &sub_echo, &m_echo_in, on_echo, ON_NEW_DATA);
    rclc_executor_add_subscription(&exec, &sub_reset, &m_reset, on_reset, ON_NEW_DATA);
    rclc_executor_add_service(&exec, &srv, &req, &res, on_add);
    sensor_msgs__msg__Temperature__init(&m_tmp);
    m_tmp.header.frame_id.data = frame; m_tmp.header.frame_id.size = 4; m_tmp.header.frame_id.capacity = sizeof frame;
    m_tmp.variance = 0.0;
    m_cnt.data = 0;
    g_ready_ms = g_ms; g_heap_after_init = (uint32_t)heap_used(); g_stage = 3;
    for (;;) rclc_executor_spin_some(&exec, RCL_MS_TO_NS(1));
}
