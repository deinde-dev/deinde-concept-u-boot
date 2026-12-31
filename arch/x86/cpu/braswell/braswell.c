// SPDX-License-Identifier: GPL-2.0+
/*
 * Copyright (C) 2017, Bin Meng <bmeng.cn@gmail.com>
 */

#include <event.h>
#include <init.h>
#include <asm/mrccache.h>
#include <asm/u-boot-x86.h>

EVENT_SPY_SIMPLE(EVT_MACH_CPU_INIT, x86_cpu_start);

int arch_misc_init(void)
{
#ifdef CONFIG_ENABLE_MRC_CACHE
	/*
	 * We intend not to check any return value here, as even MRC cache
	 * is not saved successfully, it is not a severe error that will
	 * prevent system from continuing to boot.
	 */
	mrccache_save();
#endif

	return 0;
}
