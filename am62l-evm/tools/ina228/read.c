/* TMDS62LEVM, SPRUJG8B table 2-30. Only two fitted monitor addresses.
 * Default to a combined read. Only --styles separates pointer and read.
 * Never force a driver-owned address or write a configuration byte. */
#define _XOPEN_SOURCE 700
#include <limits.h>
#include <sys/stat.h>
#include <sys/sysmacros.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/i2c-dev.h>
#include <linux/i2c.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/ioctl.h>
#include <time.h>
#include <unistd.h>
#include "ina228.h"
#ifdef BOUND
#include "rails.h"
#else
#define BUS_PATH "/dev/i2c-1"
#define CORE_ADDR 0x40
#define AUX_ADDR 0x4c
#define CORE_MOHM 20
#define AUX_MOHM 100
#endif

static long long now(void);

/* Only the bound timing trial supplies a trace. Buffer until acquisition stops. */
struct event {
    long long target, start, receive, end;
    int slot, split, addr, reg, status;
    unsigned word;
};
struct part_bus { int fd; struct event *trace; int used, slot, split; long long target; };
enum { SLOTS = 120, PER_SLOT = 14, PERIOD_NS = 50000000 };
int part_i2c_xfer(part_bus_t *bus, uint8_t a, const uint8_t *w, size_t wn, uint8_t *r, size_t rn)
{
    if ((a != 0x40 && a != 0x4c) || !w || wn != 1 || !r) return PART_PORT_NONE;
    uint8_t reg = *w;
    if (!((rn == 2 && (reg <= 2 || reg == 0x3e || reg == 0x3f)) ||
          (rn == 3 && (reg == 4 || reg == 5)))) return PART_PORT_NONE;
    if (ioctl(bus->fd, I2C_SLAVE, (unsigned long)a) < 0) return PART_PORT_FAIL;
    struct i2c_msg msgs[] = {{a, 0, 1, &reg}, {a, I2C_M_RD, (uint16_t)rn, r}};
    struct i2c_rdwr_ioctl_data io = {msgs, 2};
    if (!bus->trace) return ioctl(bus->fd, I2C_RDWR, &io) == 2 ? 0 : PART_PORT_FAIL;

    if (bus->used >= SLOTS * PER_SLOT) return PART_PORT_FAIL;
    struct event *e = &bus->trace[bus->used++];
    *e = (struct event){.target=bus->target, .slot=bus->slot, .split=bus->split, .addr=a, .reg=reg};
    e->start = now();
    if (bus->split) {
        /* The allowlist above admits exactly one register pointer byte. */
        if (write(bus->fd, &reg, 1) != 1) e->status = 1;
        else {
            e->receive = now();
            if (read(bus->fd, r, rn) != (ssize_t)rn) e->status = 2;
        }
    } else if (ioctl(bus->fd, I2C_RDWR, &io) != 2) e->status = 3;
    e->end = now();
    if (e->status) return PART_PORT_FAIL;
    for (size_t i = 0; i < rn; ++i) e->word = (e->word << 8) | r[i];
    return 0;
}

void part_delay_ms(uint32_t ms) { (void)ms; abort(); } /* unused in observation mode */
int part_pin_read(part_io_t *io, int id) { (void)io; (void)id; return PART_PORT_NONE; }

static long long now(void)
{
    struct timespec t;
    if (clock_gettime(CLOCK_MONOTONIC, &t)) exit(2);
    return t.tv_sec * 1000000000LL + t.tv_nsec;
}

static int sample(part_bus_t *bus, int run, const char *phase, int n, uint8_t addr, int mohm)
{
    ina228_observation_t s;
    long long start = now();
    errno = 0;
    int rc = ina228_observe(bus, addr, mohm / 1000., &s);
    long long end = now();
    if (rc) {
        fprintf(stderr, "addr=%02x rc=%d errno=%d\n", addr, rc, errno);
        return 1;
    }
    printf("%d,%s,%d,%lld,%lld,0x%02x,%d,0x%04x,0x%04x,0x%04x,0x%04x,0x%04x,0x%06x,0x%06x,%.9f,%.9f,%.9f\n",
           run, phase, n, start, end, addr, mohm, s.maker, s.device, s.config, s.adc_config,
           s.shunt_cal, s.shunt_word, s.bus_word, s.bus_v, s.current_a, s.power_w);
    return 0;
}

#ifdef BOUND
static int styles(part_bus_t *bus)
{
    static struct event trace[SLOTS * PER_SLOT];
    bus->trace = trace;
    long long epoch = now() + PERIOD_NS;
    int rc = 0;
    for (int n = 0; n < SLOTS; ++n) {
        bus->target = epoch + n * (long long)PERIOD_NS;
        struct timespec t = {bus->target / 1000000000LL, bus->target % 1000000000LL};
        if (clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &t, NULL)) { rc = 2; break; }
        bus->slot = n;
        /* ABBA then BAAB. Both styles occupy every position in a four-slot block. */
        bus->split = ((n % 4 == 1 || n % 4 == 2) != (n % 8 >= 4));
        ina228_observation_t s;
        if (now() >= bus->target + PERIOD_NS ||
            ina228_observe(bus, CORE_ADDR, CORE_MOHM / 1000., &s) ||
            ina228_observe(bus, AUX_ADDR, AUX_MOHM / 1000., &s) ||
            bus->used != (n + 1) * PER_SLOT || now() >= bus->target + PERIOD_NS) {
            fprintf(stderr, "incomplete or late style slot %d, stop comparison\n", n);
            rc = 1;
            break;
        }
    }
    puts("slot,target_ns,style,addr7,reg,start_ns,split_read_ns,end_ns,status,word");
    for (int i = 0; i < bus->used; ++i) {
        const struct event *e = &trace[i];
        printf("%d,%lld,%s,0x%02x,0x%02x,%lld,", e->slot, e->target,
               e->split ? "split" : "combined", e->addr, e->reg, e->start);
        if (e->receive) printf("%lld", e->receive);
        printf(",%lld,%d,", e->end, e->status);
        if (!e->status) printf("0x%x", e->word);
        putchar('\n');
    }
    return fflush(stdout) || ferror(stdout) ? 1 : rc;
}
#endif

int main(int argc, char **argv)
{
    int trial = argc == 2 && !strcmp(argv[1], "--paired");
    int timing = 0, watch = 0;
#ifdef BOUND
    watch = argc == 2 && !strcmp(argv[1], "--watch");
    timing = argc == 2 && !strcmp(argv[1], "--styles");
#endif
    if (argc != 2 || (!trial && !timing && !watch && strcmp(argv[1], "--once"))) return 2;
    part_bus_t bus = {.fd = open(BUS_PATH, O_RDWR | O_CLOEXEC)};
    if (bus.fd < 0 || flock(bus.fd, LOCK_EX | LOCK_NB)) { perror("I2C1"); return 1; }
#ifdef BOUND
    /* Check the actual adapter behind the open fd against the device tree.
     * Do not probe other buses if Linux renumbered this one. */
    struct stat st;
    char link[128], node[PATH_MAX];
    if (fstat(bus.fd, &st) || !S_ISCHR(st.st_mode)) return 1;
    snprintf(link, sizeof link, "/sys/dev/char/%u:%u/device/of_node",
             major(st.st_rdev), minor(st.st_rdev));
    if (!realpath(link, node) || strcmp(node, "/sys/firmware/devicetree/base" BUS_NODE)) {
        fprintf(stderr, "adapter node mismatch, refusing I2C access\n");
        return 1;
    }
    fprintf(stderr, "binding=%s board=%s dev=%s node=%s\n", BINDING, BOARD_HASH, BUS_PATH, node);
    if (timing) return styles(&bus);
#endif
    puts("run,phase,n,start_ns,end_ns,addr7,shunt_mohm,maker,device,config,adc_config,shunt_cal,shunt_word,bus_word,bus_v,current_a,power_w");
    volatile unsigned counter = 0;
    for (int run = 1; run <= (trial ? 3 : 1); run++) {
        for (int phase = 0; phase <= (trial ? 1 : 0); phase++) {
            int spin = phase;
#ifdef BOUND
            spin = trial && !phase; /* reverse the original order for the replication */
#endif
            const char *label = watch ? "watch" : !trial ? "check" : spin ? "spin" : "sleep";
            for (int n = 0; n < (watch ? 240 : trial ? 60 : 1); n++) {
                long long until = now() + (watch || trial ? 50000000LL : 0);
                if (sample(&bus, run, label, n, CORE_ADDR, CORE_MOHM) ||
                    sample(&bus, run, label, n, AUX_ADDR, AUX_MOHM)) return 1;
                if (watch && fflush(stdout)) return 1;
                if (spin) {
                    while (now() < until) for (int k = 0; k < 1024; ++k) counter++;
                } else if (watch || trial) {
                    struct timespec t = {until / 1000000000LL, until % 1000000000LL};
                    if (clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &t, NULL)) return 2;
                }
            }
            fflush(stdout);
        }
    }
    close(bus.fd);
    return 0;
}
