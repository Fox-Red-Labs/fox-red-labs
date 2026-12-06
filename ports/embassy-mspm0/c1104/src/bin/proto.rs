//! Two Embassy tasks on the LP-MSPM0C1104: LED1 (PA22) blinks on an Embassy timer, and a line
//! protocol answers on UART0 (PA27 TX, PA26 RX, 115200 8N1).
//! Commands: ping, count, ticks, led on, led off, led (read the pin back).
#![no_std]
#![no_main]

use core::cell::RefCell;
use core::sync::atomic::{AtomicU32, Ordering};

use critical_section::Mutex;
use embassy_executor::Spawner;
use embassy_mspm0::gpio::Flex;
use embassy_mspm0::uart::{BufferedInterruptHandler, BufferedUart, Config as UartConfig};
use embassy_mspm0::{Config, bind_interrupts, peripherals};
use embassy_time::{Duration, Instant, Timer};
use panic_halt as _;

bind_interrupts!(struct Irqs {
    UART0 => BufferedInterruptHandler<peripherals::UART0>;
});

static TOGGLES: AtomicU32 = AtomicU32::new(0);
static LED: Mutex<RefCell<Option<Flex<'static>>>> = Mutex::new(RefCell::new(None));
static mut TXB: [u8; 24] = [0; 24];
static mut RXB: [u8; 16] = [0; 16];

fn with_led<R>(f: impl FnOnce(&mut Flex<'static>) -> R) -> R {
    critical_section::with(|cs| f(LED.borrow_ref_mut(cs).as_mut().unwrap()))
}

#[embassy_executor::task]
async fn blink() {
    loop {
        Timer::after(Duration::from_millis(500)).await;
        with_led(|l| l.toggle());
        TOGGLES.store(TOGGLES.load(Ordering::Relaxed) + 1, Ordering::Relaxed);
    }
}

fn put_u64(buf: &mut [u8], mut n: u64) -> usize {
    let mut tmp = [0u8; 20];
    let mut i = 0;
    loop {
        tmp[i] = b'0' + (n % 10) as u8;
        n /= 10;
        i += 1;
        if n == 0 {
            break;
        }
    }
    for k in 0..i {
        buf[k] = tmp[i - 1 - k];
    }
    i
}

#[embassy_executor::task]
async fn serial(mut uart: BufferedUart<'static>) {
    let mut line = [0u8; 16];
    let mut n = 0usize;
    let mut b = [0u8; 1];
    loop {
        if uart.read(&mut b).await.unwrap_or(0) == 0 {
            continue;
        }
        let c = b[0];
        if c == b'\n' || c == b'\r' {
            if n == 0 {
                continue;
            }
            let mut out = [0u8; 24];
            let m = match &line[..n] {
                b"ping" => {
                    out[..4].copy_from_slice(b"pong");
                    4
                }
                b"count" => put_u64(&mut out, TOGGLES.load(Ordering::Relaxed) as u64),
                b"ticks" => put_u64(&mut out, Instant::now().as_micros()),
                b"led on" => {
                    with_led(|l| l.set_high());
                    out[..2].copy_from_slice(b"ok");
                    2
                }
                b"led off" => {
                    with_led(|l| l.set_low());
                    out[..2].copy_from_slice(b"ok");
                    2
                }
                b"led" => {
                    out[0] = if with_led(|l| l.is_high()) { b'1' } else { b'0' };
                    1
                }
                _ => {
                    out[..3].copy_from_slice(b"err");
                    3
                }
            };
            out[m] = b'\n';
            // write() can take fewer bytes than offered where the ring buffer wraps: loop until all are in.
            let mut sent = 0;
            while sent < m + 1 {
                sent += uart.write(&out[sent..m + 1]).await.unwrap_or(m + 1);
            }
            n = 0;
        } else if n < line.len() {
            line[n] = c;
            n += 1;
        } else {
            n = 0;
        }
    }
}

#[embassy_executor::main]
async fn main(spawner: Spawner) -> ! {
    let p = embassy_mspm0::init(Config::default());
    let mut led = Flex::new(p.PA22);
    led.set_low();
    led.set_as_input_output();
    critical_section::with(|cs| *LED.borrow_ref_mut(cs) = Some(led));
    let (tx, rx) = unsafe { (&mut *(&raw mut TXB), &mut *(&raw mut RXB)) };
    let uart = BufferedUart::new(p.UART0, p.PA27, p.PA26, Irqs, tx, rx, UartConfig::default()).unwrap();
    spawner.spawn(blink().unwrap());
    spawner.spawn(serial(uart).unwrap());
    loop {
        Timer::after(Duration::from_secs(3600)).await;
    }
}
