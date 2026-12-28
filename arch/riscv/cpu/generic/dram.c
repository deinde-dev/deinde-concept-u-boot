// SPDX-License-Identifier: GPL-2.0+
/*
 * Copyright (C) 2018, Bin Meng <bmeng.cn@gmail.com>
 */

#include <fdtdec.h>
#include <init.h>
#include <linux/sizes.h>

int dram_init(void)
{
	return fdtdec_setup_mem_size_base();
}
