// SPDX-License-Identifier: GPL-2.0+
/*
 * Copyright (c) 2015 Google, Inc
 */

#include <event.h>
#include <fdtdec.h>
#include <init.h>
#include <netdev.h>
#include <asm/u-boot-x86.h>

EVENT_SPY_SIMPLE(EVT_MACH_CPU_INIT, x86_cpu_init_f);

void board_final_init(void)
{
}
