// SPDX-License-Identifier: GPL-2.0+
/*
 * Copyright (C) 2009 Samsung Electronics
 * Minkyu Kang <mk7.kang@samsung.com>
 */
#include <display_options.h>
#include <event.h>
#include <fdtdec.h>
#include <init.h>
#include <asm/global_data.h>
#include <asm/io.h>
#include <asm/arch/clk.h>

DECLARE_GLOBAL_DATA_PTR;

/* Default is s5pc100 */
unsigned int s5p_cpu_id = 0xC100;
/* Default is EVT1 */
unsigned int s5p_cpu_rev = 1;

static int s5p_read_cpu_id(void)
{
	s5p_set_cpu_id();

	return 0;
}
EVENT_SPY_SIMPLE_IF(CONFIG_EVENT_MACH_CPU_INIT, EVT_MACH_CPU_INIT,
		    s5p_read_cpu_id);

/* SPL calls this directly */
int arch_cpu_init(void)
{
	return s5p_read_cpu_id();
}

u32 get_device_type(void)
{
	return s5p_cpu_id;
}

static int s5p_show_cpu(void)
{
	const char *cpu_model;
	int len;

	/* For SoC with no real CPU ID in naming convention. */
	cpu_model = fdt_getprop(gd->fdt_blob, 0, "cpu-model", &len);
	if (cpu_model)
		printf("CPU:   %.*s @ ", len, cpu_model);
	else
		printf("CPU:   %s%X @ ", s5p_get_cpu_name(), s5p_cpu_id);

	print_freq(get_arm_clk(), "\n");

	return 0;
}
EVENT_SPY_SIMPLE_IF(CONFIG_DISPLAY_CPUINFO_SOC, EVT_SHOW_CPU_INFO,
		    s5p_show_cpu);
