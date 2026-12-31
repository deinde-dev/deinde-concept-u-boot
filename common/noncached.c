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
#include <asm/system.h>
#include <linux/kernel.h>
#include <linux/types.h>

/* Region which is reserved below the malloc() area, as a cached address */
static ulong noncached_start;
static ulong noncached_size;

/* Space which is available for allocation, as a non-cached address */
static phys_addr_t noncached_next;
static phys_addr_t noncached_end;

void noncached_set_region(void)
{
	noncached_map(noncached_start, noncached_size);
}

int noncached_init(void)
{
	ulong end;

	/* If this calculation changes, update board_f.c:reserve_noncached() */
	end = ALIGN(mem_malloc_start, MMU_SECTION_SIZE) - MMU_SECTION_SIZE;
	noncached_size = ALIGN(CONFIG_SYS_NONCACHED_MEMORY, MMU_SECTION_SIZE);
	noncached_start = end - noncached_size;

	debug("mapping memory %lx-%lx non-cached\n", noncached_start, end);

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
