// SPDX-License-Identifier: GPL-2.0+
/*
 * Non-cached memory region for use by drivers
 *
 * (C) Copyright 2002
 * Wolfgang Denk, DENX Software Engineering, wd@denx.de.
 */

#include <cpu_func.h>
#include <log.h>
#include <malloc.h>
#include <asm/global_data.h>
#include <asm/system.h>
#include <linux/kernel.h>
#include <linux/types.h>

DECLARE_GLOBAL_DATA_PTR;

/* Region which is reserved below the malloc() area, as a cached address */
static ulong noncached_start;
static ulong noncached_size;

/* Space which is available for allocation, as a non-cached address */
static phys_addr_t noncached_next;
static phys_addr_t noncached_end;

/**
 * noncached_base() - Work out the start of the region
 *
 * @malloc_start: Start of the malloc() area
 * Return: start address of the region
 */
static ulong noncached_base(ulong malloc_start)
{
	return ALIGN(malloc_start, MMU_SECTION_SIZE) - MMU_SECTION_SIZE -
		ALIGN(CONFIG_SYS_NONCACHED_MEMORY, MMU_SECTION_SIZE);
}

int noncached_reserve(void)
{
	/*
	 * This is called just after reserve_malloc(), so gd->start_addr_sp has
	 * the value which mem_malloc_start has after relocation, when
	 * noncached_init() is called
	 */
	gd->start_addr_sp = noncached_base(gd->start_addr_sp);
	debug("Reserving %dM for noncached_alloc() at: %08lx\n",
	      CONFIG_SYS_NONCACHED_MEMORY >> 20, gd->start_addr_sp);

	return 0;
}

void noncached_set_region(void)
{
	noncached_map(noncached_start, noncached_size);
}

int noncached_init(void)
{
	noncached_start = noncached_base(mem_malloc_start);
	noncached_size = ALIGN(CONFIG_SYS_NONCACHED_MEMORY, MMU_SECTION_SIZE);

	debug("mapping memory %lx-%lx non-cached\n", noncached_start,
	      noncached_start + noncached_size);

	noncached_next = noncached_map(noncached_start, noncached_size);
	noncached_end = noncached_next + noncached_size;

	return 0;
}

phys_addr_t noncached_alloc(size_t size, size_t align)
{
	phys_addr_t next = ALIGN(noncached_next, align);

	if (next >= noncached_end || (noncached_end - next) < size)
		return 0;

	debug("allocated %zu bytes of uncached memory @%pa\n", size, &next);
	noncached_next = next + size;

	return next;
}
