/* BeagleY-AI MCU R5F: Zephyr hello banner plus an RPMsg echo endpoint, loaded and started by Linux remoteproc.
 * Based on Zephyr's samples/subsys/ipc/openamp_rsc_table (remote role). Changes from the sample:
 *  - one endpoint, "rpmsg-echo", that echoes every message with no message limit
 *  - console is the RAM console; it is flushed from the data cache after every print so Linux sees it in trace0
 *  - three board quirks handled here (same ones as the earlier three-ways image): tick timer compare enable,
 *    mailbox page as device memory, and the remoteproc shutdown handshake on the mailbox
 *  - the 2 MB window with the vrings, the rpmsg buffers and the resource table is mapped non-cacheable
 */
#include <zephyr/kernel.h>
#include <zephyr/device.h>
#include <zephyr/cache.h>
#include <zephyr/version.h>
#include <zephyr/sys/printk.h>
#include <zephyr/drivers/ipm.h>
#include <string.h>

#include <openamp/open_amp.h>
#include <metal/sys.h>
#include <metal/io.h>
#include <resource_table.h>
#include <addr_translation.h>

#if !DT_HAS_CHOSEN(zephyr_ipc_shm)
#error "Needs zephyr,ipc_shm"
#endif

#define SHM_START_ADDR DT_REG_ADDR(DT_CHOSEN(zephyr_ipc_shm))
#define SHM_SIZE       DT_REG_SIZE(DT_CHOSEN(zephyr_ipc_shm))

#define RP_MBOX_SHUTDOWN     0xFFFFFF14u
#define RP_MBOX_SHUTDOWN_ACK 0xFFFFFF15u

extern char ram_console_buf[];

/* printk, then push the console buffer out of the data cache so the trace buffer shows it */
#define tprintk(...)                                                                                  \
	do {                                                                                          \
		printk(__VA_ARGS__);                                                                  \
		sys_cache_data_flush_range(ram_console_buf, CONFIG_RAM_CONSOLE_BUFFER_SIZE);          \
	} while (0)

static const struct device *const ipm_handle = DEVICE_DT_GET(DT_CHOSEN(zephyr_ipc));

static metal_phys_addr_t shm_physmap = SHM_START_ADDR;
static metal_phys_addr_t rsc_tab_physmap;
static struct metal_io_region shm_io_data;
static struct metal_io_region rsc_io_data;
static struct metal_io_region *shm_io = &shm_io_data;
static struct metal_io_region *rsc_io = &rsc_io_data;
static struct rpmsg_virtio_device rvdev;
static void *rsc_table;
static struct rpmsg_device *rpdev;
static struct rpmsg_endpoint echo_ept;

static K_SEM_DEFINE(data_sem, 0, 1);
static volatile uint32_t echoed, echo_err, kicks;

/* ---- board quirks ---- */

/* MPU region r (0 to 15): base, size 2^n bytes, normal memory, non-cacheable, shareable, full access, no execute */
static void mpu_noncacheable(uint32_t r, uint32_t base, uint32_t log2size)
{
	__asm__ volatile("mcr p15, 0, %0, c6, c2, 0" ::"r"(r));                      /* RGNR */
	__asm__ volatile("mcr p15, 0, %0, c6, c1, 0" ::"r"(base));                   /* DRBAR */
	__asm__ volatile("mcr p15, 0, %0, c6, c1, 4" ::"r"(0x130Cu));                /* DRACR: XN, AP=3, TEX=001 S */
	__asm__ volatile("mcr p15, 0, %0, c6, c1, 2" ::"r"(((log2size - 1) << 1) | 1)); /* DRSR */
	__asm__ volatile("dsb\n\tisb" ::: "memory");
}

/* Mailbox page (29010000, 4 KB): shareable device memory (the default map makes it cacheable) */
static void mailbox_page_device(void)
{
	sys_cache_data_invd_range((void *)0x29010000u, 0x1000);
	__asm__ volatile("mcr p15, 0, %0, c6, c2, 0" ::"r"(11u));
	__asm__ volatile("mcr p15, 0, %0, c6, c1, 0" ::"r"(0x29010000u));
	__asm__ volatile("mcr p15, 0, %0, c6, c1, 4" ::"r"(0x1301u));
	__asm__ volatile("mcr p15, 0, %0, c6, c1, 2" ::"r"(0x17u));
	__asm__ volatile("dsb\n\tisb" ::: "memory");
}

/* Tick timer: ti_dmtimer's back-to-back TCLR writes drop the compare-enable bit on this write-posted timer */
#define TMR(o) (*(volatile uint32_t *)(0x04800000u + (o)))
static void timer_fix(void)
{
	while (TMR(0x48)) {
	}
	TMR(0x38) |= 0x40;
	while (TMR(0x48)) {
	}
	TMR(0x4c) = TMR(0x3c) + 2500u;
	while (TMR(0x48)) {
	}
}

/* ---- mailbox ---- */

static void ipm_cb(const struct device *dev, void *context, uint32_t id, volatile void *data)
{
	uint32_t v = data ? *(volatile uint32_t *)data : 0;

	if (v == RP_MBOX_SHUTDOWN) {
		uint32_t ack = RP_MBOX_SHUTDOWN_ACK;

		ipm_send(ipm_handle, 0, 0, &ack, 4);
		for (;;) {
			__asm__ volatile("wfi");
		}
	}
	kicks++;
	k_sem_give(&data_sem);
}

int mailbox_notify(void *priv, uint32_t id)
{
	ARG_UNUSED(priv);
	for (int i = 0; i < 1000; i++) {
		if (ipm_send(ipm_handle, 0, 0, &id, 4) != -EBUSY) {
			break;
		}
	}
	return 0;
}

/* ---- RPMsg ---- */

static int echo_cb(struct rpmsg_endpoint *ept, void *data, size_t len, uint32_t src, void *priv)
{
	if (rpmsg_send(ept, data, len) < 0) {
		echo_err++;
	} else {
		echoed++;
	}
	return RPMSG_SUCCESS;
}

static void new_service_cb(struct rpmsg_device *rdev, const char *name, uint32_t src)
{
	tprintk("unexpected ns announce %s\n", name);
}

static int platform_init(void)
{
	struct metal_init_params metal_params = METAL_INIT_DEFAULTS;
	int rsc_size;

	if (metal_init(&metal_params)) {
		return -1;
	}
	metal_io_init(shm_io, (void *)SHM_START_ADDR, &shm_physmap, SHM_SIZE, -1, 0,
		      addr_translation_get_ops(shm_physmap));
	rsc_table_get(&rsc_table, &rsc_size);
	rsc_tab_physmap = (uintptr_t)rsc_table;
	metal_io_init(rsc_io, rsc_table, &rsc_tab_physmap, rsc_size, -1, 0, NULL);
	if (!device_is_ready(ipm_handle)) {
		return -2;
	}
	ipm_register_callback(ipm_handle, ipm_cb, NULL);
	if (ipm_set_enabled(ipm_handle, 1)) {
		return -3;
	}
	return 0;
}

static struct rpmsg_device *create_vdev(void)
{
	struct fw_rsc_vdev_vring *vr;
	struct virtio_device *vdev;

	vdev = rproc_virtio_create_vdev(VIRTIO_DEV_DEVICE, VDEV_ID, rsc_table_to_vdev(rsc_table), rsc_io,
					NULL, mailbox_notify, NULL);
	if (!vdev) {
		return NULL;
	}
	rproc_virtio_wait_remote_ready(vdev);
	vr = rsc_table_get_vring0(rsc_table);
	if (rproc_virtio_init_vring(vdev, 0, vr->notifyid, (void *)vr->da, rsc_io, vr->num, vr->align)) {
		return NULL;
	}
	vr = rsc_table_get_vring1(rsc_table);
	if (rproc_virtio_init_vring(vdev, 1, vr->notifyid, (void *)vr->da, rsc_io, vr->num, vr->align)) {
		return NULL;
	}
	if (rpmsg_init_vdev(&rvdev, vdev, new_service_cb, shm_io, NULL)) {
		return NULL;
	}
	return rpmsg_virtio_get_rpmsg_device(&rvdev);
}

/* low priority: print the echo count when it changes */
static void status_thread(void *a, void *b, void *c)
{
	uint32_t last = 0;

	for (;;) {
		k_msleep(1000);
		if (echoed != last) {
			last = echoed;
			tprintk("t=%u ms echoed=%u err=%u kicks=%u\n", (uint32_t)k_uptime_get(), last, echo_err,
				kicks);
		}
	}
}
K_THREAD_DEFINE(status_tid, 1024, status_thread, NULL, NULL, NULL, 14, 0, 0);

int main(void)
{
	int rc;

	timer_fix();
	mailbox_page_device();
	/* vrings, rpmsg buffers (a1000000, 1 MB) and resource table (a1100000, 1 MB) */
	mpu_noncacheable(12, 0xa1000000u, 21);
	/* FIFO 1 keeps messages across a Linux reboot: drain it */
	for (int i = 0; i < 8 && *(volatile uint32_t *)0x290100c4u; i++) {
		(void)*(volatile uint32_t *)0x29010044u;
	}

	tprintk("hello from the BeagleY-AI MCU R5F: Zephyr %s on %s\n", KERNEL_VERSION_STRING, CONFIG_BOARD);
	rc = platform_init();
	if (rc) {
		tprintk("platform_init failed %d\n", rc);
		return 0;
	}
	tprintk("waiting for Linux (virtio status)\n");
	rpdev = create_vdev();
	if (!rpdev) {
		tprintk("create_vdev failed\n");
		return 0;
	}
	rc = rpmsg_create_ept(&echo_ept, rpdev, "rpmsg-echo", RPMSG_ADDR_ANY, RPMSG_ADDR_ANY, echo_cb, NULL);
	if (rc) {
		tprintk("create_ept failed %d\n", rc);
		return 0;
	}
	tprintk("rpmsg-echo endpoint up, uptime %u ms\n", (uint32_t)k_uptime_get());

	for (;;) {
		k_sem_take(&data_sem, K_FOREVER);
		rproc_virtio_notified(rvdev.vdev, VRING1_ID);
	}
	return 0;
}
