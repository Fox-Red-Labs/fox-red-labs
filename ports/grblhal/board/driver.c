/*
  driver.c - grblHAL driver for the TI AM13E230 (Cortex-M33, 200 MHz), LP-AM13E230 LaunchPad

  Part of grblHAL. Licence: GNU GPL version 3 or later, as the grblHAL core.
  Structure follows the grblHAL template and SAMD21 drivers (Terje Io, GPL-3.0); the peripheral code is new.

  What is real: stepper timer (TIMG12, 32-bit, 12.5 MHz), step-pulse timer (TIMG4, one-shot), three axes of
  step and direction outputs, UC4 serial stream, 1 ms SysTick, and a proof counter that reads every step and
  direction pin back through the GPIO input path in the pulse-off interrupt.
  What is stubbed: settings are kept in RAM only (the non-volatile write is a no-op), limit, probe, control,
  spindle and coolant have no pins (inputs read as "not triggered"; outputs are remembered in RAM).
*/

#include "ti_sdk_dl_config.h"
#include "driver.h"

#include <string.h>
#include <stdio.h>

#include "grbl/hal.h"
#include "grbl/protocol.h"
#include "grbl/state_machine.h"
#include "grbl/spindle_control.h"
#include "grbl/report.h"
#include "grbl/system.h"
#include "grbl/settings.h"
#include "grbl/planner.h"
#include "grbl/gcode.h"

#define CPU_HZ        200000000UL
#define STEP_TIMER_HZ 100000000UL       // TIMG12 and TIMG4 count BUSCLK (100 MHz) with no divider; the tick spacing in the report confirms it
#define PULSE_TIMER_HZ STEP_TIMER_HZ
#define AXES          3

// ---- pins -------------------------------------------------------------------------------------------------------------

static const uint32_t step_pin[AXES] = { STEP_STEP_X_PIN, STEP_STEP_Y_PIN, STEP_STEP_Z_PIN };   // all on GPIO1
#define STEP_ALL (STEP_STEP_X_PIN | STEP_STEP_Y_PIN | STEP_STEP_Z_PIN)
#define STEP_PORT_REGS GPIO1
#define DIR_X_PORT_REGS GPIO1
#define DIR_YZ_PORT_REGS GPIO0                                                                   // Y and Z on GPIO0
#define DIR_YZ_ALL (DIR_DIR_Y_PIN | DIR_DIR_Z_PIN)

static const uint32_t step_iomux[AXES] = { STEP_STEP_X_IOMUX, STEP_STEP_Y_IOMUX, STEP_STEP_Z_IOMUX };
static const uint32_t dir_iomux[AXES]  = { DIR_DIR_X_IOMUX, DIR_DIR_Y_IOMUX, DIR_DIR_Z_IOMUX };

// ---- proof counters (the "custom report") -----------------------------------------------------------------------------

typedef struct {
    uint32_t issued_fwd[AXES], issued_rev[AXES];    // step pulses started by the driver, by direction output level
    uint32_t pad_fwd[AXES], pad_rev[AXES];          // step pulses seen high at the pin in the pulse-off interrupt, by direction pin level
    uint32_t pulses;                                // pulse starts
    uint32_t merged;                                // pulse starts that found the previous pulse still on
    uint32_t sp_n, sp_min, sp_max;                  // spacing between pulse starts, CPU cycles (all intervals)
    uint64_t sp_sum;
    uint32_t j_n;                                   // steady-state intervals (rate unchanged for three ticks)
    int32_t  j_min, j_max;                          // error of a steady interval against the programmed period, CPU cycles
    uint64_t j_abs_sum;
    uint32_t i_n, i_min, i_max;                     // stepper interrupt body (core callback and pulse start), CPU cycles
    uint64_t i_sum;
    uint32_t w_n, w_min, w_max;                     // pulse width, start to pad read, CPU cycles
    uint64_t w_sum;
} proof_t;

static proof_t proof;
static volatile bool pulse_active = false;
static volatile uint8_t pulse_phase = 0;                // 0 idle, 1 waiting out the step pulse delay, 2 pulse on
static uint32_t pulse_t0, last_start, last_start_valid;
static uint32_t period_hist[3];                     // programmed timer period for the last three ticks (timer ticks)
static uint32_t period_prog = 0, last_tick;
static bool tick_valid = false;
static uint8_t active_step_bits;                    // axes with a pulse in flight (logical bits)
static axes_signals_t dir_state;                    // logical direction output last written (1 = negative)

static void proof_reset (void)
{
    __disable_irq();
    memset(&proof, 0, sizeof(proof));
    proof.sp_min = proof.w_min = proof.i_min = 0xFFFFFFFFu;
    proof.j_min = 0x7FFFFFFF;
    proof.j_max = -0x7FFFFFFF;
    last_start_valid = false;
    __enable_irq();
}

// ---- state kept in RAM for the stubbed signals --------------------------------------------------------------------------

static spindle_state_t spindle_ram_state = {0};
static coolant_state_t coolant_ram_state = {0};
static delay_t delay_ms = {0};
static volatile uint32_t ms_ticks = 0;

// ---- millisecond delay and tick -----------------------------------------------------------------------------------------

static void driver_delay_ms (uint32_t ms, delay_callback_ptr callback)
{
    if((delay_ms.ms = ms) > 0) {
        if(!(delay_ms.callback = callback)) {
            while(delay_ms.ms)
                grbl.on_execute_delay(state_get());
        }
    } else if(callback)
        callback();
}

static uint32_t millis (void)
{
    return ms_ticks;
}

static uint64_t micros (void)
{
    uint32_t ms, val;

    do {
        ms = ms_ticks;
        val = SysTick->VAL;
    } while(ms != ms_ticks);

    return (uint64_t)ms * 1000ULL + (uint64_t)(((CPU_HZ / 1000UL) - 1UL - val) / (CPU_HZ / 1000000UL));
}

void SysTick_Handler (void)
{
    ms_ticks++;
    serialPoll();

    if(delay_ms.ms && !(--delay_ms.ms) && delay_ms.callback) {
        delay_callback_ptr cb = delay_ms.callback;
        delay_ms.callback = NULL;
        cb();
    }
}

// ---- step and direction outputs -----------------------------------------------------------------------------------------

// Logical axis bits (bit0 X, bit1 Y, bit2 Z) to pin masks.
static inline uint32_t step_mask (axes_signals_t bits)
{
    uint32_t m = 0;

    if(bits.x) m |= STEP_STEP_X_PIN;
    if(bits.y) m |= STEP_STEP_Y_PIN;
    if(bits.z) m |= STEP_STEP_Z_PIN;

    return m;
}

static inline void set_step_outputs (axes_signals_t step_out)
{
    step_out.value ^= settings.steppers.step_invert.mask;
    DL_GPIO_writePinsVal(STEP_PORT_REGS, STEP_ALL, step_mask(step_out));
}

static inline void set_dir_outputs (axes_signals_t dir_out)
{
    dir_state = dir_out;
    dir_out.value ^= settings.steppers.dir_invert.mask;
    DL_GPIO_writePinsVal(DIR_X_PORT_REGS, DIR_DIR_X_PIN, dir_out.x ? DIR_DIR_X_PIN : 0);
    DL_GPIO_writePinsVal(DIR_YZ_PORT_REGS, DIR_YZ_ALL, (dir_out.y ? DIR_DIR_Y_PIN : 0) | (dir_out.z ? DIR_DIR_Z_PIN : 0));
}

static void stepperEnable (axes_signals_t enable, bool hold)
{
    (void)enable;
    (void)hold;     // no enable pin: nothing is wired to this port
}

// Pulse end: read the step and direction pins back through the GPIO input path, count, then drive the steps low.
static void pulse_end (void)
{
    uint32_t t1 = DWT->CYCCNT;
    uint32_t sp = DL_GPIO_readPins(STEP_PORT_REGS, STEP_ALL);
    uint32_t dx = DL_GPIO_readPins(DIR_X_PORT_REGS, DIR_DIR_X_PIN);
    uint32_t dyz = DL_GPIO_readPins(DIR_YZ_PORT_REGS, DIR_YZ_ALL);

    axes_signals_t stepped = {0}, neg = {0};

    stepped.x = !!(sp & STEP_STEP_X_PIN); stepped.y = !!(sp & STEP_STEP_Y_PIN); stepped.z = !!(sp & STEP_STEP_Z_PIN);
    neg.x = !!dx; neg.y = !!(dyz & DIR_DIR_Y_PIN); neg.z = !!(dyz & DIR_DIR_Z_PIN);
    stepped.value ^= settings.steppers.step_invert.mask;    // pin level back to logical: 1 = step active
    neg.value ^= settings.steppers.dir_invert.mask;         // 1 = negative direction

    for(uint32_t a = 0; a < AXES; a++) {
        if(stepped.mask & (1u << a)) {
            if(neg.mask & (1u << a))
                proof.pad_rev[a]++;
            else
                proof.pad_fwd[a]++;
        }
    }

    uint32_t w = t1 - pulse_t0;
    proof.w_n++; proof.w_sum += w;
    if(w < proof.w_min) proof.w_min = w;
    if(w > proof.w_max) proof.w_max = w;

    set_step_outputs((axes_signals_t){0});
    pulse_active = false;
    pulse_phase = 0;
}

// ---- stepper handlers ---------------------------------------------------------------------------------------------------

static void stepperWakeUp (void)
{
    hal.stepper.enable((axes_signals_t){AXES_BITMASK}, false);

    DL_TimerG_stopCounter(STEPPER_TIMER_INST);
    DL_TimerG_clearInterruptStatus(STEPPER_TIMER_INST, DL_TIMER_INTERRUPT_ZERO_EVENT);
    period_prog = hal.f_step_timer / 500;               // 2 ms: time for the drivers to wake up
    period_hist[0] = period_hist[1] = period_hist[2] = 0;
    last_start_valid = false;
    tick_valid = false;
    DL_TimerG_setLoadValue(STEPPER_TIMER_INST, period_prog - 1);
    DL_TimerG_startCounter(STEPPER_TIMER_INST);
}

static void stepperGoIdle (bool clear_signals)
{
    DL_TimerG_stopCounter(STEPPER_TIMER_INST);
    DL_TimerG_clearInterruptStatus(STEPPER_TIMER_INST, DL_TIMER_INTERRUPT_ZERO_EVENT);
    last_start_valid = false;
    tick_valid = false;

    if(pulse_phase) {                                   // a pulse in flight: count one that is on, drop one still waiting out its delay
        DL_TimerG_stopCounter(PULSE_TIMER_INST);
        DL_TimerG_clearInterruptStatus(PULSE_TIMER_INST, DL_TIMER_INTERRUPT_ZERO_EVENT);
        if(pulse_active)
            pulse_end();
        pulse_phase = 0;
    }

    if(clear_signals) {
        set_step_outputs((axes_signals_t){0});
        set_dir_outputs((axes_signals_t){0});
    }
}

static void stepperCyclesPerTick (uint32_t cycles_per_tick)
{
    if(cycles_per_tick < 2)
        cycles_per_tick = 2;
    period_prog = cycles_per_tick;
    DL_TimerG_setLoadValue(STEPPER_TIMER_INST, cycles_per_tick - 1);
}

static uint32_t pulse_ticks = 126, pulse_delay_ticks = 0;
static axes_signals_t next_step_out;

// Drive the step pins high, remember when, and count what was issued (by the direction output level).
static void begin_pulse (axes_signals_t step_out)
{
    uint32_t now = DWT->CYCCNT;

    if(pulse_active)
        proof.merged++;                                 // previous pulse still on: its pad read is lost

    set_step_outputs(step_out);
    pulse_active = true;
    pulse_phase = 2;
    pulse_t0 = now;
    DL_TimerG_setLoadValue(PULSE_TIMER_INST, pulse_ticks);
    DL_TimerG_startCounter(PULSE_TIMER_INST);

    for(uint32_t a = 0; a < AXES; a++) {
        if(step_out.mask & (1u << a)) {
            if(dir_state.mask & (1u << a))
                proof.issued_rev[a]++;
            else
                proof.issued_fwd[a]++;
        }
    }
    proof.pulses++;
}

static void stepperPulseStart (stepper_t *stepper)
{
    uint32_t now = DWT->CYCCNT;
    bool dir_changed = stepper->dir_changed.bits != 0;

    if(dir_changed) {
        stepper->dir_changed.bits = 0;
        set_dir_outputs(stepper->dir_out);
    }

    if(stepper->step_out.bits) {
        if(dir_changed && pulse_delay_ticks) {          // step pulse delay after a direction change
            next_step_out = stepper->step_out;
            pulse_phase = 1;
            DL_TimerG_setLoadValue(PULSE_TIMER_INST, pulse_delay_ticks);
            DL_TimerG_startCounter(PULSE_TIMER_INST);
        } else
            begin_pulse(stepper->step_out);

        // Spacing between pulse starts, and its error against the period the timer was programmed with.
        if(last_start_valid) {
            uint32_t d = now - last_start;
            proof.sp_n++; proof.sp_sum += d;
            if(d < proof.sp_min) proof.sp_min = d;
            if(d > proof.sp_max) proof.sp_max = d;
        }
        last_start = now;
        last_start_valid = true;
    }

}

void STEPPER_TIMER_INT_Handler (void)
{
    uint32_t now = DWT->CYCCNT;

    DL_TimerG_clearInterruptStatus(STEPPER_TIMER_INST, DL_TIMER_INTERRUPT_ZERO_EVENT);

    // Interrupt-to-interrupt spacing against the programmed period, over runs of equal periods only.
    if(tick_valid && period_hist[0] == period_hist[1] && period_hist[1] == period_hist[2] && period_hist[0]) {
        int32_t e = (int32_t)(now - last_tick) - (int32_t)(period_hist[0] * (CPU_HZ / STEP_TIMER_HZ));
        proof.j_n++;
        proof.j_abs_sum += (uint32_t)(e < 0 ? -e : e);
        if(e < proof.j_min) proof.j_min = e;
        if(e > proof.j_max) proof.j_max = e;
    }
    last_tick = now;
    tick_valid = true;
    period_hist[2] = period_hist[1]; period_hist[1] = period_hist[0]; period_hist[0] = period_prog;

    hal.stepper.interrupt_callback();

    uint32_t d = DWT->CYCCNT - now;
    proof.i_n++; proof.i_sum += d;
    if(d < proof.i_min) proof.i_min = d;
    if(d > proof.i_max) proof.i_max = d;
}

void PULSE_TIMER_INT_Handler (void)
{
    DL_TimerG_clearInterruptStatus(PULSE_TIMER_INST, DL_TIMER_INTERRUPT_ZERO_EVENT);
    if(pulse_phase == 1)
        begin_pulse(next_step_out);
    else if(pulse_active)
        pulse_end();
}

// ---- stubbed signals ----------------------------------------------------------------------------------------------------

static void limitsEnable (bool on, axes_signals_t homing_cycle)
{
    (void)on; (void)homing_cycle;
}

static limit_signals_t limitsGetState (void)
{
    limit_signals_t signals = {0};

    signals.min.mask = settings.limits.invert.mask;     // reads as "not triggered"
    signals.min.value ^= settings.limits.invert.mask;

    return signals;
}

static control_signals_t systemGetState (void)
{
    control_signals_t signals = {0};

    signals.value = settings.control_invert.value;
    signals.value ^= settings.control_invert.value;

    return signals;
}

static void probeConfigure (bool is_probe_away, bool probing)
{
    (void)is_probe_away; (void)probing;
}

static probe_state_t probeGetState (void)
{
    probe_state_t state = { .connected = Off, .triggered = Off };

    return state;
}

static void spindleSetState (spindle_ptrs_t *spindle, spindle_state_t state, float rpm)
{
    (void)spindle; (void)rpm;
    spindle_ram_state = state;
}

static spindle_state_t spindleGetState (spindle_ptrs_t *spindle)
{
    (void)spindle;
    return spindle_ram_state;
}

static void coolantSetState (coolant_state_t mode)
{
    coolant_ram_state = mode;
}

static coolant_state_t coolantGetState (void)
{
    return coolant_ram_state;
}

// ---- atomic helpers -----------------------------------------------------------------------------------------------------

static void bitsSetAtomic (volatile uint_fast16_t *ptr, uint_fast16_t bits)
{
    __disable_irq();
    *ptr |= bits;
    __enable_irq();
}

static uint_fast16_t bitsClearAtomic (volatile uint_fast16_t *ptr, uint_fast16_t bits)
{
    __disable_irq();
    uint_fast16_t prev = *ptr;
    *ptr &= ~bits;
    __enable_irq();
    return prev;
}

static uint_fast16_t valueSetAtomic (volatile uint_fast16_t *ptr, uint_fast16_t value)
{
    __disable_irq();
    uint_fast16_t prev = *ptr;
    *ptr = value;
    __enable_irq();
    return prev;
}

// ---- settings changed ---------------------------------------------------------------------------------------------------

static void settings_changed (settings_t *s, settings_changed_flags_t changed)
{
    (void)changed;

    float us = s->steppers.pulse_microseconds;
    int32_t t = (int32_t)(us * (PULSE_TIMER_HZ / 1.0e6f)) - 1;

    pulse_ticks = t < 2 ? 2 : (uint32_t)t;

    t = (int32_t)(s->steppers.pulse_delay_microseconds * (PULSE_TIMER_HZ / 1.0e6f)) - 1;
    pulse_delay_ticks = s->steppers.pulse_delay_microseconds > 0.0f ? (t < 2 ? 2 : (uint32_t)t) : 0;
}

// ---- driver setup -------------------------------------------------------------------------------------------------------

static bool driver_setup (settings_t *s)
{
    // Read-back path for the proof counter: switch the input stage on for the six output pins.
    for(uint32_t a = 0; a < AXES; a++) {
        IOMUX->SECCFG.PINCM[step_iomux[a]] |= IOMUX_PINCM_INENA_ENABLE;
        IOMUX->SECCFG.PINCM[dir_iomux[a]] |= IOMUX_PINCM_INENA_ENABLE;
    }

    DL_TimerG_stopCounter(STEPPER_TIMER_INST);
    DL_TimerG_stopCounter(PULSE_TIMER_INST);

    // Both timers count BUSCLK (100 MHz) with no divider and no prescaler, so one tick is 10 ns. SysConfig's default is divide by 8.
    static const DL_TimerG_ClockConfig pulse_clock = {
        .clockSel = DL_TIMER_CLOCK_BUSCLK, .divideRatio = DL_TIMER_CLOCK_DIVIDE_1, .prescale = 0U
    };
    DL_TimerG_setClockConfig(PULSE_TIMER_INST, (DL_TimerG_ClockConfig *)&pulse_clock);
    DL_TimerG_setClockConfig(STEPPER_TIMER_INST, (DL_TimerG_ClockConfig *)&pulse_clock);

    NVIC_SetPriority(PULSE_TIMER_INT, 0);
    NVIC_SetPriority(STEPPER_TIMER_INT, 1);
    NVIC_EnableIRQ(PULSE_TIMER_INT);
    NVIC_EnableIRQ(STEPPER_TIMER_INT);

    proof_reset();
    settings_changed(s, (settings_changed_flags_t){0});

    hal.stepper.go_idle(true);

    return true;
}

// ---- proof report: $STEPS, $STEPS=0 resets, and |PP: in the real-time report ----------------------------------------------

static void report_proof (void)
{
    char buf[480];
    uint32_t n = 0, a;
    uint32_t sp_mean = proof.sp_n ? (uint32_t)(proof.sp_sum / proof.sp_n) : 0;
    uint32_t jabs = proof.j_n ? (uint32_t)(proof.j_abs_sum / proof.j_n) : 0;
    uint32_t imean = proof.i_n ? (uint32_t)(proof.i_sum / proof.i_n) : 0;
    uint32_t wmean = proof.w_n ? (uint32_t)(proof.w_sum / proof.w_n) : 0;

    n += snprintf(buf + n, sizeof(buf) - n, "[STEPS:pad_fwd=%lu,%lu,%lu;pad_rev=%lu,%lu,%lu;iss_fwd=%lu,%lu,%lu;iss_rev=%lu,%lu,%lu;",
                  (unsigned long)proof.pad_fwd[0], (unsigned long)proof.pad_fwd[1], (unsigned long)proof.pad_fwd[2],
                  (unsigned long)proof.pad_rev[0], (unsigned long)proof.pad_rev[1], (unsigned long)proof.pad_rev[2],
                  (unsigned long)proof.issued_fwd[0], (unsigned long)proof.issued_fwd[1], (unsigned long)proof.issued_fwd[2],
                  (unsigned long)proof.issued_rev[0], (unsigned long)proof.issued_rev[1], (unsigned long)proof.issued_rev[2]);
    n += snprintf(buf + n, sizeof(buf) - n, "pulses=%lu;merged=%lu;sp_n=%lu;sp_min=%lu;sp_max=%lu;sp_mean=%lu;",
                  (unsigned long)proof.pulses, (unsigned long)proof.merged, (unsigned long)proof.sp_n,
                  (unsigned long)(proof.sp_n ? proof.sp_min : 0), (unsigned long)proof.sp_max, (unsigned long)sp_mean);
    n += snprintf(buf + n, sizeof(buf) - n, "j_n=%lu;j_min=%ld;j_max=%ld;j_abs=%lu;i_n=%lu;i_min=%lu;i_max=%lu;i_mean=%lu;w_min=%lu;w_max=%lu;w_mean=%lu;core=",
                  (unsigned long)proof.j_n, (long)(proof.j_n ? proof.j_min : 0), (long)(proof.j_n ? proof.j_max : 0), (unsigned long)jabs,
                  (unsigned long)proof.i_n, (unsigned long)(proof.i_n ? proof.i_min : 0), (unsigned long)proof.i_max, (unsigned long)imean,
                  (unsigned long)(proof.w_n ? proof.w_min : 0), (unsigned long)proof.w_max, (unsigned long)wmean);
    for(a = 0; a < AXES; a++)
        n += snprintf(buf + n, sizeof(buf) - n, "%s%ld", a ? "," : "", (long)sys.position[a]);
    snprintf(buf + n, sizeof(buf) - n, "]" ASCII_EOL);

    hal.stream.write(buf);
}

static status_code_t cmd_steps (sys_state_t state, char *args)
{
    (void)state;

    if(args && (*args == '0' || *args == 'Z' || *args == 'z')) {
        if(*args != '0') {                              // $STEPS=Z: also set the machine position to zero (idle only)
            if(state != STATE_IDLE && !(state & (STATE_ALARM|STATE_ESTOP)))
                return Status_IdleError;
            hal.stepper.go_idle(true);
            memset(sys.position, 0, sizeof(sys.position));
            plan_sync_position();
            gc_sync_position();
        }
        proof_reset();
    } else
        report_proof();

    return Status_OK;
}

static const sys_command_t proof_commands[] = {
    { "STEPS", cmd_steps, { .allow_blocking = On }, { .str = "Pin read-back step counts and spacing; $STEPS=0 clears them, $STEPS=Z also zeroes the machine position." } }
};

static sys_commands_t proof_command_list = {
    .n_commands = sizeof(proof_commands) / sizeof(sys_command_t),
    .commands = proof_commands
};

static on_realtime_report_ptr on_realtime_report;

static void realtime_report (stream_write_ptr stream_write, report_tracking_flags_t report)
{
    char buf[64];
    int32_t pos[AXES];

    for(uint32_t a = 0; a < AXES; a++)
        pos[a] = (int32_t)(proof.pad_fwd[a] - proof.pad_rev[a]);

    snprintf(buf, sizeof(buf), "|PP:%ld,%ld,%ld", (long)pos[0], (long)pos[1], (long)pos[2]);
    stream_write(buf);

    if(on_realtime_report)
        on_realtime_report(stream_write, report);
}

static on_report_options_ptr on_report_options;

static void report_options (bool newopt)
{
    on_report_options(newopt);

    if(!newopt)
        hal.stream.write("[PLUGIN:Pin read-back step counter v1.0]" ASCII_EOL);
}

// ---- driver entry -------------------------------------------------------------------------------------------------------

bool driver_init (void)
{
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;     // DWT cycle counter for the spacing statistics
    DWT->CYCCNT = 0;
    DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;

    SysTick->LOAD = (CPU_HZ / 1000UL) - 1UL;
    SysTick->VAL = 0;
    NVIC_SetPriority(SysTick_IRQn, (1 << __NVIC_PRIO_BITS) - 1);
    SysTick->CTRL = SysTick_CTRL_CLKSOURCE_Msk | SysTick_CTRL_TICKINT_Msk | SysTick_CTRL_ENABLE_Msk;

    hal.info = "AM13E230";
    hal.driver_version = "261204";
    hal.driver_url = "https://github.com/grblHAL";
    hal.board = BOARD_NAME;
    hal.board_url = BOARD_URL;
    hal.driver_setup = driver_setup;
    hal.f_step_timer = STEP_TIMER_HZ;
    hal.f_mcu = CPU_HZ / 1000000UL;
    hal.step_us_min = 1.0f;
    hal.rx_buffer_size = RX_BUFFER_SIZE;
    hal.delay_ms = driver_delay_ms;
    hal.settings_changed = settings_changed;

    hal.stepper.wake_up = stepperWakeUp;
    hal.stepper.go_idle = stepperGoIdle;
    hal.stepper.enable = stepperEnable;
    hal.stepper.cycles_per_tick = stepperCyclesPerTick;
    hal.stepper.pulse_start = stepperPulseStart;

    hal.limits.enable = limitsEnable;
    hal.limits.get_state = limitsGetState;

    hal.coolant.set_state = coolantSetState;
    hal.coolant.get_state = coolantGetState;

    hal.probe.configure = probeConfigure;
    hal.probe.get_state = probeGetState;

    hal.control.get_state = systemGetState;

    static const spindle_ptrs_t spindle = {
        .type = SpindleType_Basic,
        .ref_id = SPINDLE_ONOFF0_DIR,
        .set_state = spindleSetState,
        .get_state = spindleGetState,
        .cap = {
            .gpio_controlled = Off,
            .direction = On
        }
    };

    spindle_register(&spindle, "RAM only spindle");

    stream_connect(serialInit());

    // Settings: no non-volatile storage. The core keeps its RAM copy and loads defaults at power-up; writes stay in RAM.
    hal.nvs.type = NVS_None;

    hal.irq_enable = __enable_irq;
    hal.irq_disable = __disable_irq;
    hal.set_bits_atomic = bitsSetAtomic;
    hal.clear_bits_atomic = bitsClearAtomic;
    hal.set_value_atomic = valueSetAtomic;
    hal.get_micros = micros;
    hal.get_elapsed_ticks = millis;

    hal.limits_cap = (limit_signals_t){ .min.mask = AXES_BITMASK };
    hal.coolant_cap.flood = On;
    hal.coolant_cap.mist = On;
    hal.driver_cap.step_pulse_delay = On;
    hal.driver_cap.amass_level = 3;
    hal.driver_cap.control_pull_up = Off;
    hal.driver_cap.limits_pull_up = Off;
    hal.driver_cap.probe_pull_up = Off;

    system_register_commands(&proof_command_list);

    on_realtime_report = grbl.on_realtime_report;
    grbl.on_realtime_report = realtime_report;
    on_report_options = grbl.on_report_options;
    grbl.on_report_options = report_options;

    return hal.version == 10;
}
