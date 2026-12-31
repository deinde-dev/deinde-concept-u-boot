// SPDX-License-Identifier: GPL-2.0

#include <cpu_func.h>
#include <dm.h>
#include <event.h>
#include <init.h>
#include <wdt.h>
#include <dm/uclass-internal.h>

static int airoha_enable_icache(void)
{
	icache_enable();

	return 0;
}
EVENT_SPY_SIMPLE(EVT_MACH_CPU_INIT, airoha_enable_icache);

void enable_caches(void)
{
	/* Enable D-cache. I-cache is already enabled in start.S */
	dcache_enable();
}
