// SPDX-License-Identifier: GPL-2.0

#include <event.h>
#include <fdtdec.h>
#include <init.h>
#include <linux/sizes.h>
#include <sysreset.h>
#include <asm/armv8/mmu.h>
#include <asm/global_data.h>
#include <asm/system.h>

DECLARE_GLOBAL_DATA_PTR;

static int an7581_show_cpu(void)
{
	printf("CPU:   Airoha AN7581\n");
	return 0;
}
EVENT_SPY_SIMPLE_IF(CONFIG_DISPLAY_CPUINFO_SOC, EVT_SHOW_CPU_INFO,
		    an7581_show_cpu);

int dram_init(void)
{
	return fdtdec_setup_mem_size_base();
}

static int an7581_set_dram_banks(void)
{
	gd->dram[0].start = gd->ram_base;
	gd->dram[0].size = get_effective_memsize();

	if (gd->ram_size > SZ_2G) {
		gd->dram[1].start = gd->ram_base + SZ_2G;
		gd->dram[1].size = gd->ram_size - SZ_2G;
	}

	return 0;
}
EVENT_SPY_SIMPLE(EVT_DRAM_BANKS, an7581_set_dram_banks);

void reset_cpu(void)
{
	psci_system_reset();
}

static struct mm_region an7581_mem_map[] = {
	{
		/* DDR, 32-bit area */
		.virt = 0x80000000UL,
		.phys = 0x80000000UL,
		.size = SZ_2G,
		.attrs = PTE_BLOCK_MEMTYPE(MT_NORMAL) | PTE_BLOCK_OUTER_SHARE,
	}, {
		/* DDR, 64-bit area */
		.virt = 0x100000000UL,
		.phys = 0x100000000UL,
		.size = SZ_4G + SZ_2G,
		.attrs = PTE_BLOCK_MEMTYPE(MT_NORMAL) | PTE_BLOCK_OUTER_SHARE,
	}, {
		.virt = 0x00000000UL,
		.phys = 0x00000000UL,
		.size = 0x40000000UL,
		.attrs = PTE_BLOCK_MEMTYPE(MT_DEVICE_NGNRNE) |
			 PTE_BLOCK_NON_SHARE |
			 PTE_BLOCK_PXN | PTE_BLOCK_UXN
	}, {
		/* List terminator */
	}
};
struct mm_region *mem_map = an7581_mem_map;
