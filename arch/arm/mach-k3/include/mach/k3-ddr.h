/* SPDX-License-Identifier: GPL-2.0+ */
/*
 * Copyright (C) 2024, Texas Instruments Incorporated - https://www.ti.com/
 */

#ifndef _K3_DDR_H_
#define _K3_DDR_H_

#include <spl.h>

/* We need 4 extra entries for:
 * 1. SoC peripherals
 * 2. Flash
 * 3. PCIe 4GB Windows for AM68, AM69, J7200, J721E, J721S2, J742S2 and J784S4 SoCs
 * 4. Sentinel value
 */
#define K3_MEM_MAP_LEN			((CONFIG_NR_DRAM_BANKS) + 4)
#define K3_MEM_MAP_FIRST_BANK_IDX	3

int dram_init(void);
int dram_init_banksize(void);

/**
 * k3_limit_ram_top() - Limit the memory which U-Boot uses
 *
 * A board can provide this to update gd->ram_top, if U-Boot must stay out of
 * some of the memory. Both SPL and U-Boot proper call it.
 *
 * Return: 0 if OK, -ve on error
 */
int k3_limit_ram_top(void);

void fixup_ddr_driver_for_ecc(struct spl_image_info *spl_image);
void fixup_memory_node(struct spl_image_info *spl_image);

#endif /* _K3_DDR_H_ */
