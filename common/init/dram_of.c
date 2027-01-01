// SPDX-License-Identifier: GPL-2.0+
/*
 * Set up the DRAM, reading its size from the devicetree
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

#define LOG_CATEGORY UCLASS_RAM

#include <dm.h>
#include <fdtdec.h>
#include <init.h>
#include <log.h>

int dram_init(void)
{
	if (IS_ENABLED(CONFIG_RAM_DRAM_INIT)) {
		struct udevice *dev;
		int ret;

		ret = uclass_get_device(UCLASS_RAM, 0, &dev);
		if (ret)
			return log_msg_ret("ram", ret);
	}

	return fdtdec_setup_mem_size_base();
}
