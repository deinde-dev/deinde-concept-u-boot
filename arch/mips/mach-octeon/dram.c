// SPDX-License-Identifier: GPL-2.0+
/*
 * Copyright (C) 2020 Stefan Roese <sr@denx.de>
 */

#include <config.h>
#include <dm.h>
#include <event.h>
#include <ram.h>
#include <asm/global_data.h>
#include <linux/compat.h>
#include <display_options.h>

DECLARE_GLOBAL_DATA_PTR;

#define UBOOT_RAM_SIZE_MAX	0x10000000ULL

int dram_init(void)
{
	if (IS_ENABLED(CONFIG_RAM_OCTEON)) {
		struct ram_info ram;
		struct udevice *dev;
		int ret;

		ret = uclass_get_device(UCLASS_RAM, 0, &dev);
		if (ret) {
			debug("DRAM init failed: %d\n", ret);
			return ret;
		}

		ret = ram_get_info(dev, &ram);
		if (ret) {
			debug("Cannot get DRAM size: %d\n", ret);
			return ret;
		}

		gd->ram_size = ram.size;
		debug("SDRAM base=%lx, size=%lx\n",
		      (unsigned long)ram.base, (unsigned long)ram.size);
	} else {
		/*
		 * No DDR init yet -> run in L2 cache
		 */
		gd->ram_size = (4 << 20);
		gd->dram[0].size = gd->ram_size;
		gd->dram[1].size = 0;
	}

	return 0;
}

static int octeon_show_ram_info(void)
{
	if (IS_ENABLED(CONFIG_RAM_OCTEON)) {
		struct ram_info ram;
		struct udevice *dev;
		int ret;

		ret = uclass_get_device(UCLASS_RAM, 0, &dev);
		if (ret) {
			debug("DRAM init failed: %d\n", ret);
			return ret;
		}

		ret = ram_get_info(dev, &ram);
		if (ret) {
			debug("Cannot get DRAM size: %d\n", ret);
			return ret;
		}

		printf(" (");
		print_size(ram.size, " total)");
	}

	return 0;
}
EVENT_SPY_SIMPLE(EVT_SHOW_RAM_INFO, octeon_show_ram_info);

phys_size_t get_effective_memsize(void)
{
	return UBOOT_RAM_SIZE_MAX;
}

static int octeon_limit_ram_top(void)
{
	/* Map a maximum of 256MiB - set the address, not the size */
	if (IS_ENABLED(CONFIG_RAM_OCTEON))
		gd->ram_top = CFG_SYS_SDRAM_BASE + min(gd->ram_size,
						       UBOOT_RAM_SIZE_MAX);

	return 0;
}

phys_addr_t board_get_usable_ram_top(phys_size_t total_size)
{
	octeon_limit_ram_top();

	return gd->ram_top;
}
