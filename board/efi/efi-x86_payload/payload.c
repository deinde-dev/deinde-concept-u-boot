// SPDX-License-Identifier: GPL-2.0+
/*
 * Copyright (C) 2018, Bin Meng <bmeng.cn@gmail.com>
 */

#include <event.h>
#include <init.h>
#include <usb.h>

static int efi_payload_init_pci(void)
{
	/*
	 * Make sure PCI bus is enumerated so that peripherals on the PCI bus
	 * can be discovered by their drivers
	 */
	pci_init();

	return 0;
}
EVENT_SPY_SIMPLE(EVT_BOARD_EARLY_INIT_R, efi_payload_init_pci);
