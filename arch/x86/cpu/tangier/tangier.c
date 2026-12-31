// SPDX-License-Identifier: GPL-2.0+
/*
 * Copyright (c) 2017 Intel Corporation
 */

#include <event.h>
#include <init.h>
#include <asm/u-boot-x86.h>

/*
 * Miscellaneous platform dependent initializations
 */
EVENT_SPY_SIMPLE(EVT_MACH_CPU_INIT, x86_cpu_init_f);
