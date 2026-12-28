// SPDX-License-Identifier: GPL-2.0+
/*
 * Copyright (C) 2019 Intel Corporation <www.intel.com>
 */

#include <event.h>
#include <init.h>

static int slimbootloader_init_pci(void)
{
	/*
	 * Make sure PCI bus is enumerated so that peripherals on the PCI bus
	 * can be discovered by their drivers.
	 *
	 * Slim Bootloader has already done PCI bus enumeration before loading
	 * U-Boot, so U-Boot needs to preserve PCI configuration.
	 * Therefore, '# CONFIG_PCI_PNP is not set' is included in defconfig.
	 */
	pci_init();

	return 0;
}
EVENT_SPY_SIMPLE(EVT_BOARD_EARLY_INIT_R, slimbootloader_init_pci);
