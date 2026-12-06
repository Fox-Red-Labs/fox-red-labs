/* Fox Red Labs: WAMR platform functions for bare metal on the LP-AM243 R5F core 0. No threads, no files, no locks.
 * Memory comes from the pool the application hands to wasm_runtime_full_init(); os_malloc is not used by the runtime in that mode. */
#include "platform_api_vmcore.h"
#include "platform_api_extension.h"
#include <kernel/dpl/ClockP.h>

extern void frl_console_write(const char *s, int n);
extern uint8_t *frl_stack_boundary(void);

int bh_platform_init(void) { return 0; }
void bh_platform_destroy(void) {}

void *os_malloc(unsigned size) { (void)size; return NULL; }
void *os_realloc(void *ptr, unsigned size) { (void)ptr; (void)size; return NULL; }
void os_free(void *ptr) { (void)ptr; }
int os_dumps_proc_mem_info(char *out, unsigned int size) { (void)out; (void)size; return -1; }

int os_vprintf(const char *fmt, va_list ap)
{
    char buf[256];
    int n = vsnprintf(buf, sizeof buf, fmt, ap);
    if (n > (int)sizeof buf - 1) n = (int)sizeof buf - 1;
    if (n > 0) frl_console_write(buf, n);
    return n;
}
int os_printf(const char *fmt, ...) { va_list ap; va_start(ap, fmt); int n = os_vprintf(fmt, ap); va_end(ap); return n; }

uint64 os_time_get_boot_us(void) { return ClockP_getTimeUsec(); }
uint64 os_time_thread_cputime_us(void) { return ClockP_getTimeUsec(); }
korp_tid os_self_thread(void) { return 1; }
uint8 *os_thread_get_stack_boundary(void) { return frl_stack_boundary(); }
void os_thread_jit_write_protect_np(bool enabled) { (void)enabled; }

int os_mutex_init(korp_mutex *m) { (void)m; return 0; }
int os_mutex_destroy(korp_mutex *m) { (void)m; return 0; }
int os_mutex_lock(korp_mutex *m) { (void)m; return 0; }
int os_mutex_unlock(korp_mutex *m) { (void)m; return 0; }

/* Linear memories come from the runtime's own pool: no MMU, so "mapping" is an allocation (as in the RIOT port) */
void *os_mmap(void *hint, size_t size, int prot, int flags, os_file_handle file)
{
    void *addr; (void)hint; (void)prot; (void)flags; (void)file;
    if (size >= UINT32_MAX) return NULL;
    if ((addr = BH_MALLOC((uint32)size))) memset(addr, 0, (uint32)size);
    return addr;
}
void os_munmap(void *addr, size_t size) { (void)size; BH_FREE(addr); }
int os_mprotect(void *addr, size_t size, int prot) { (void)addr; (void)size; (void)prot; return 0; }
void *os_mremap(void *old_addr, size_t old_size, size_t new_size) { return os_mremap_slow(old_addr, old_size, new_size); }
void os_dcache_flush(void) {}
void os_icache_flush(void *start, size_t len) { (void)start; (void)len; }
os_raw_file_handle os_invalid_raw_handle(void) { return -1; }
