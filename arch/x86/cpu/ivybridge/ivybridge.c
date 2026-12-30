// SPDX-License-Identifier: GPL-2.0+
/*
 * Copyright (C) 2016, Bin Meng <bmeng.cn@gmail.com>
 */

#include <event.h>
#include <init.h>
#include <asm/processor.h>
#include <asm/u-boot-x86.h>

EVENT_SPY_SIMPLE(EVT_MACH_CPU_INIT, x86_cpu_start);
