// SPDX-License-Identifier: GPL-2.0+
/*
 * Board init file for all histb boards
 *
 * (C) Copyright 2023 Yang Xiwen <forbidden405@outlook.com>
 */

#include <init.h>
#include <asm/system.h>

int __weak board_init(void)
{
	return 0;
}

void __weak reset_cpu(void)
{
	psci_system_reset();
}
