// SPDX-License-Identifier: GPL-2.0

#include <cpu_func.h>
#include <dm.h>
#include <init.h>
#include <wdt.h>
#include <dm/uclass-internal.h>

static int airoha_enable_icache(void)
{
	icache_enable();

	return 0;
}

int arch_cpu_init(void)
{
	return airoha_enable_icache();
}

void enable_caches(void)
{
	/* Enable D-cache. I-cache is already enabled in start.S */
	dcache_enable();
}
