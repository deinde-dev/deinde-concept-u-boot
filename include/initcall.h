/* SPDX-License-Identifier: GPL-2.0+ */
/*
 * Copyright (c) 2011 The Chromium OS Authors.
 */

#ifndef __INITCALL_H
#define __INITCALL_H

#include <asm/types.h>
#include <event.h>
#include <hang.h>
#include <u-boot/schedule.h>

_Static_assert(EVT_COUNT < 256, "Can only support 256 event types with 8 bits");

/*
 * These use (printf)() so that all the calls can share the same code, which is
 * not possible if CONFIG_PRINTF_PACK provides a separate string for each
 */
#define INITCALL(_call) \
	do { \
		if (_call()) { \
			(printf)("%s(): initcall %s() failed\n", __func__, \
				 #_call); \
			hang(); \
		} \
	} while (0)

/*
 * Call a function only if a Kconfig option is enabled. The function must be
 * declared even if it is not, but need not be defined, since the compiler drops
 * the call
 */
#define INITCALL_IF(_cfg, _call) \
	do { \
		if (IS_ENABLED(_cfg)) \
			INITCALL(_call); \
	} while (0)

#define INITCALL_EVT(_evt)	event_notify_init(_evt)

/* Reset the watchdog, if there is one. This cannot fail */
#define WATCHDOG_RESET() \
	do { \
		if (IS_ENABLED(CONFIG_WATCHDOG) || \
		    IS_ENABLED(CONFIG_HW_WATCHDOG)) \
			schedule(); \
	} while (0)

#endif
