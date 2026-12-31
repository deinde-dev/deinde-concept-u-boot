// SPDX-License-Identifier: GPL-2.0
/*
 * Author: Mikhail Kshevetskiy <mikhail.kshevetskiy@iopsys.eu>
 */
#include <event.h>
#include <fdtdec.h>
#include <init.h>
#include <sysreset.h>
#include <asm/system.h>
#include <linux/io.h>

static int en7523_show_cpu(void)
{
	printf("CPU:   Airoha EN7523/EN7529/EN7562\n");
	return 0;
}
EVENT_SPY_SIMPLE_IF(CONFIG_DISPLAY_CPUINFO_SOC, EVT_SHOW_CPU_INFO,
		    en7523_show_cpu);

int dram_init(void)
{
	return fdtdec_setup_mem_size_base();
}

void __noreturn reset_cpu(void)
{
	writel(0x80000000, 0x1FB00040);
	while (1) {
		/* loop forever */
	}
}
