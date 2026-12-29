/* Linux host test. Substitute the clock and bus before including the acquisition
 * code. Never call the board entry point or open a device. */
#define main board_entry
#define ioctl stub_ioctl
#define read stub_read
#define write stub_write
#define clock_gettime stub_clock
#define clock_nanosleep stub_sleep
#include "read.c"
#undef main
#include <assert.h>
#include <stdarg.h>

static long long tick;
static int addr, reg = -1;

int stub_clock(clockid_t id, struct timespec *t)
{
    assert(id == CLOCK_MONOTONIC);
    t->tv_sec = tick / 1000000000LL;
    t->tv_nsec = tick % 1000000000LL;
    return 0;
}

int stub_sleep(clockid_t id, int flags, const struct timespec *t, struct timespec *unused)
{
    assert(id == CLOCK_MONOTONIC && flags == TIMER_ABSTIME && !unused);
    long long next = t->tv_sec * 1000000000LL + t->tv_nsec;
    assert(next > tick);
    tick = next + (getenv("LATE") ? PERIOD_NS : 1000);
    return 0;
}

static void supply(int pointer, uint8_t *out, size_t len)
{
    assert(len == (pointer == 4 || pointer == 5 ? 3u : 2u));
    unsigned word;
    switch (pointer) {
    case 0x3e: word = 0x5449; break;
    case 0x3f: word = 0x2281; break;
    case 0: word = 0; break;
    case 1: word = 0xfb68; break;
    case 2: word = 0x1000; break;
    case 4: word = addr == 0x40 ? 0x65d80 : 0x1350; break;
    case 5: word = addr == 0x40 ? 0xf000 : 0x41c70; break;
    default: abort();
    }
    while (len) { out[--len] = word & 255; word >>= 8; }
}

int stub_ioctl(int fd, unsigned long op, ...)
{
    assert(fd == -1 && reg < 0);
    va_list args;
    va_start(args, op);
    if (op == I2C_SLAVE) {
        addr = va_arg(args, unsigned long);
        va_end(args);
        assert(addr == 0x40 || addr == 0x4c);
        return 0;
    }
    assert(op == I2C_RDWR);
    struct i2c_rdwr_ioctl_data *io = va_arg(args, struct i2c_rdwr_ioctl_data *);
    va_end(args);
    struct i2c_msg *m = io->msgs;
    assert(io->nmsgs == 2 && m[0].addr == addr && !m[0].flags && m[0].len == 1);
    assert(m[1].addr == addr && m[1].flags == I2C_M_RD);
    supply(*m[0].buf, m[1].buf, m[1].len);
    tick += 300000;
    return getenv("SHORT_IOCTL") ? 1 : 2;
}

ssize_t stub_write(int fd, const void *p, size_t n)
{
    assert(fd == -1 && n == 1 && reg < 0);
    reg = *(const uint8_t *)p;
    tick += 100000;
    return getenv("SHORT_POINTER") ? 0 : 1;
}

ssize_t stub_read(int fd, void *p, size_t n)
{
    assert(fd == -1 && reg >= 0);
    supply(reg, p, n);
    reg = -1;
    tick += 300000;
    return getenv("SHORT_READ") ? 1 : (ssize_t)n;
}

int main(void)
{
    part_bus_t bus = {.fd = -1};
    int rc = styles(&bus);
    if (!rc) {
        assert(bus.used == 1680);
        for (int i = 0; i < bus.used; ++i) {
            struct event *e = &bus.trace[i];
            int slot = i / 14;
            assert(e->slot == slot && e->target == (slot + 1) * 50000000LL);
            assert(e->split == ("ABBA"[slot % 4] == ((slot / 4) % 2 ? 'A' : 'B')));
            assert(e->addr == (i % 14 < 7 ? 0x40 : 0x4c));
            assert(e->reg == ((int[]){0x3e,0x3f,0,1,2,4,5})[i % 7]);
            assert(e->start == e->target + 1000 + (i % 14) * (e->split ? 400000 : 300000));
            assert(e->receive == (e->split ? e->start + 100000 : 0));
            assert(e->end == e->start + (e->split ? 400000 : 300000));
        }
    }
    return rc;
}
