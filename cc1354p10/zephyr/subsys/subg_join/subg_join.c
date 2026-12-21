/*
 * subg_join: MeshCoP Thread join at boot for a Zephyr OpenThread image.
 *
 * No dataset and no network key in the image: with nothing stored, bring the interface
 * up, start the MeshCoP joiner with the PSKd, start Thread when it succeeds, try again
 * after CONFIG_SUBG_JOIN_RETRY_S when it fails. With a dataset stored (an earlier join,
 * or typed on the shell) the joiner is not used.
 *
 * Zephyr has CONFIG_OPENTHREAD_JOINER_AUTOSTART, but that runs once inside
 * openthread_run(), does not retry, and is not reached with OPENTHREAD_MANUAL_START,
 * which an image that starts Thread itself sets. Hence this file. It uses only OpenThread's public API and
 * Zephyr's openthread.h; nothing of CHIP.
 *
 * Options: Kconfig in this folder. Turned on with join.conf (see there).
 * SPDX-License-Identifier: Apache-2.0
 * Copyright (c) 2026, rupolom
 */
#include <zephyr/kernel.h>
#include <zephyr/sys/printk.h>
#include <zephyr/sys/util.h>

#include <openthread.h>
#include <openthread/dataset.h>
#include <openthread/instance.h>
#include <openthread/ip6.h>
#include <openthread/joiner.h>
#include <openthread/thread.h>

/* The PSKd comes from the build command only; it is empty in every file. */
static const char subg_join_pskd[] = CONFIG_SUBG_JOIN_PSKD;

static K_SEM_DEFINE(subg_join_kick, 1, 1); /* 1: the first attempt is due */
static uint32_t subg_join_delay_ms = CONFIG_SUBG_JOIN_FIRST_DELAY_MS;
static uint32_t subg_join_attempts;

static void subg_join_again(void)
{
	subg_join_delay_ms = CONFIG_SUBG_JOIN_RETRY_S * MSEC_PER_SEC;
	k_sem_give(&subg_join_kick);
}

/* Called on the OpenThread thread, with OpenThread's mutex held. */
static void subg_join_done(otError error, void *context)
{
	ARG_UNUSED(context);

	if (error == OT_ERROR_NONE) {
		error = otThreadSetEnabled(openthread_get_default_instance(), true);
		printk("subg: joiner success, Thread start (%d)\n", (int)error);
		return;
	}
	printk("subg: joiner failed (%d), retry in %d s\n", (int)error, CONFIG_SUBG_JOIN_RETRY_S);
	subg_join_again();
}

/* One attempt. Returns true when there is nothing more for this thread to do. */
static bool subg_join_attempt(void)
{
	struct otInstance *ot = openthread_get_default_instance();
	otError error;
	bool finished = false;

	if (ot == NULL) { /* OpenThread not up yet */
		subg_join_again();
		return false;
	}

	openthread_mutex_lock();
	if (otDatasetIsCommissioned(ot)) {
		finished = true;
		if (IS_ENABLED(CONFIG_SUBG_JOIN_START_STORED) &&
		    otThreadGetDeviceRole(ot) == OT_DEVICE_ROLE_DISABLED) {
			error = otIp6SetEnabled(ot, true);
			if (error == OT_ERROR_NONE) {
				error = otThreadSetEnabled(ot, true);
			}
			printk("subg: Thread dataset stored, joiner not needed, Thread start (%d)\n",
			       (int)error);
		} else {
			printk("subg: Thread dataset stored, joiner not needed\n");
		}
	} else {
		error = otIp6SetEnabled(ot, true);
		if (error == OT_ERROR_NONE) {
			error = otJoinerStart(ot, subg_join_pskd, NULL, "SubG", "zephyr-subg", "1",
					      NULL, subg_join_done, NULL);
		}
		subg_join_attempts++;
		printk("subg: joiner started (%d), attempt %u\n", (int)error,
		       (unsigned int)subg_join_attempts);
		/* BUSY: an attempt is running (started on the shell); its end is not ours
		 * to see, so look again later. INVALID_ARGS: the PSKd is malformed and will
		 * stay so. */
		if (error == OT_ERROR_INVALID_ARGS) {
			printk("subg: PSKd refused, joiner stopped\n");
			finished = true;
		} else if (error != OT_ERROR_NONE) {
			subg_join_again();
		}
	}
	openthread_mutex_unlock();
	return finished;
}

static void subg_join_thread(void *p1, void *p2, void *p3)
{
	ARG_UNUSED(p1);
	ARG_UNUSED(p2);
	ARG_UNUSED(p3);

	if (subg_join_pskd[0] == '\0') {
		printk("subg: no PSKd in this build (CONFIG_SUBG_JOIN_PSKD), joiner not started\n");
		if (!IS_ENABLED(CONFIG_SUBG_JOIN_START_STORED)) {
			return;
		}
	}
	for (;;) {
		k_sem_take(&subg_join_kick, K_FOREVER);
		k_msleep(subg_join_delay_ms);
		if (subg_join_pskd[0] == '\0') {
			/* Only the stored-dataset start is left to do. */
			struct otInstance *ot = openthread_get_default_instance();

			if (ot == NULL) {
				subg_join_again();
				continue;
			}
			openthread_mutex_lock();
			if (otDatasetIsCommissioned(ot) &&
			    otThreadGetDeviceRole(ot) == OT_DEVICE_ROLE_DISABLED) {
				otError error = otIp6SetEnabled(ot, true);

				if (error == OT_ERROR_NONE) {
					error = otThreadSetEnabled(ot, true);
				}
				printk("subg: Thread dataset stored, Thread start (%d)\n", (int)error);
			}
			openthread_mutex_unlock();
			return;
		}
		if (subg_join_attempt()) {
			return;
		}
	}
}

K_THREAD_DEFINE(subg_join_tid, CONFIG_SUBG_JOIN_STACK_SIZE, subg_join_thread, NULL, NULL, NULL,
		K_LOWEST_APPLICATION_THREAD_PRIO, 0, 0);
