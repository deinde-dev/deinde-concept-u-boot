/* SPDX-License-Identifier: GPL-2.0+ */
/*
 * (C) Copyright 2000-2009
 * Wolfgang Denk, DENX Software Engineering, wd@denx.de.
 * Copyright 2019 Google LLC
 */

#ifndef __CPU_LEGACY_H
#define __CPU_LEGACY_H

#include <linux/types.h>

/*
 * Multicore arch functions
 *
 * These should be moved to use the CPU uclass.
 */
int cpu_status(u32 nr);
int cpu_reset(u32 nr);
int cpu_disable(u32 nr);
int cpu_release(u32 nr, int argc, char *const argv[]);

static inline int cpumask_next(int cpu, unsigned int mask)
{
	for (cpu++; !((1 << cpu) & mask); cpu++)
		;

	return cpu;
}

#define for_each_cpu(iter, cpu, num_cpus, mask) \
	for (iter = 0, cpu = cpumask_next(-1, mask); \
	     iter < num_cpus; \
	     iter++, cpu = cpumask_next(cpu, mask)) \

int cpu_numcores(void);
int cpu_num_dspcores(void);
u32 cpu_mask(void);
u32 cpu_dsp_mask(void);
int is_core_valid(unsigned int core);

void smp_set_core_boot_addr(unsigned long addr, int corenr);
void smp_kick_all_cpus(void);

int icache_status(void);
void icache_enable(void);
void icache_disable(void);
int dcache_status(void);
void dcache_enable(void);
void dcache_disable(void);
void mmu_disable(void);
int mmu_status(void);

/* arch/$(ARCH)/lib/cache.c */
void enable_caches(void);

/**
 * unlock_ram_in_cache() - Stop using the L1 cache as RAM
 *
 * This is only available on PowerPC, with CONFIG_SYS_INIT_RAM_LOCK
 */
void unlock_ram_in_cache(void);

/**
 * cpu_sync() - Wait for memory accesses to finish and discard prefetched code
 *
 * This is only available on PowerPC
 *
 * Return: 0 (always succeeds)
 */
int cpu_sync(void);

void flush_cache(unsigned long addr, unsigned long size);
void flush_dcache_all(void);
void flush_dcache_range(unsigned long start, unsigned long stop);
void invalidate_dcache_range(unsigned long start, unsigned long stop);
void invalidate_dcache_all(void);
void invalidate_icache_all(void);

enum pgprot_attrs {
	MMU_ATTR_RO,
	MMU_ATTR_RX,
	MMU_ATTR_RW,
};

/** pgprot_set_attrs() - Set page table permissions
 *
 * @addr: Physical address start
 * @size: size of memory to change
 * @perm: New permissions
 *
 * Return: 0 on success, error otherwise.
 **/
int pgprot_set_attrs(phys_addr_t addr, size_t size, enum pgprot_attrs perm);

/**
 * noncached_reserve() - Reserve space for the non-cached memory region
 *
 * This is called before relocation, immediately after space is reserved for the
 * malloc() area. It moves gd->start_addr_sp down.
 *
 * Return: 0 (always)
 */
int noncached_reserve(void);

/**
 * noncached_init() - Initialize non-cached memory region
 *
 * Initialize non-cached memory area. This memory region will be typically
 * located right below the malloc() area and mapped uncached in the MMU.
 *
 * It is called during the generic post-relocation init sequence.
 *
 * Return: 0 if OK
 */
int noncached_init(void);

/**
 * noncached_map() - Map a region of memory as non-cached
 *
 * This is provided by each architecture which supports
 * CONFIG_SYS_HAS_NONCACHED_MEMORY
 *
 * @start: Start address of the region, aligned to MMU_SECTION_SIZE
 * @size: Size of the region, a multiple of MMU_SECTION_SIZE
 * Return: Address to use for accessing the region without the cache
 */
phys_addr_t noncached_map(ulong start, ulong size);

/**
 * noncached_set_region() - Map the non-cached memory region again
 *
 * This is needed when the data cache is turned on after noncached_init()
 */
void noncached_set_region(void);

/**
 * noncached_alloc() - Allocate memory from the non-cached region
 *
 * There is no way to free this memory
 *
 * @size: Number of bytes to allocate
 * @align: Required alignment, a power of two
 * Return: Address of the memory, or 0 if there is not enough space
 */
phys_addr_t noncached_alloc(size_t size, size_t align);

enum {
	/* Disable caches (else flush caches but leave them active) */
	CBL_DISABLE_CACHES		= 1 << 0,
	CBL_SHOW_BOOTSTAGE_REPORT	= 1 << 1,

	CBL_ALL				= 3,
};

/**
 * Clean up ready for linux
 *
 * @param flags		Flags to control what is done
 */
int cleanup_before_linux_select(int flags);

void reset_cpu(void);

#endif
