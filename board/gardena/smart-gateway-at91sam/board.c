// SPDX-License-Identifier: GPL-2.0+
/*
 * Copyright (C) 2012 Atmel Corporation
 * Copyright (C) 2019 Stefan Roese <sr@denx.de>
 */

#include <config.h>
#include <debug_uart.h>
#include <env.h>
#include <event.h>
#include <init.h>
#include <led.h>
#include <asm/arch/at91_common.h>
#include <asm/arch/clk.h>
#include <asm/global_data.h>

DECLARE_GLOBAL_DATA_PTR;

static void at91_prepare_cpu_var(void)
{
	env_set("cpu", get_cpu_name());
}

static int gardena_at91sam_set_cpu(void)
{
	at91_prepare_cpu_var();

	return 0;
}

int board_late_init(void)
{
	return gardena_at91sam_set_cpu();
}

#ifdef CONFIG_DEBUG_UART_BOARD_INIT
void board_debug_uart_init(void)
{
	at91_seriald_hw_init();
}
#endif

static int gardena_at91sam_init_debug_uart(void)
{
#ifdef CONFIG_DEBUG_UART
	debug_uart_init();
#endif
	return 0;
}
EVENT_SPY_SIMPLE(EVT_BOARD_EARLY_INIT_F, gardena_at91sam_init_debug_uart);

int board_init(void)
{
	/* Address of boot parameters */
	gd->bd->bi_boot_params = CFG_SYS_SDRAM_BASE + 0x100;

	return 0;
}

int dram_init(void)
{
	gd->ram_size = get_ram_size((void *)CFG_SYS_SDRAM_BASE,
				    CFG_SYS_SDRAM_SIZE);

	return 0;
}
