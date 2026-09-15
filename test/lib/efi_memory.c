// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * Test memory functions
 *
 * Copyright (c) 2025 Heinrich Schuchardt <xypron.glpk@gmx.de>
 */

#include <efi_api.h>
#include <efi_loader.h>
#include <malloc.h>
#include <mapmem.h>
#include <memalign.h>
#include <test/lib.h>
#include <test/test.h>
#include <test/ut.h>

static int lib_test_efi_alloc_aligned_pages(struct unit_test_state *uts)
{
	efi_status_t ret;

	void *addr;
	unsigned long align = 0x400000;

	addr = efi_alloc_aligned_pages(4096, EFI_PERSISTENT_MEMORY_TYPE,
				       EFI_PAGE_SIZE);
	ut_asserteq_ptr(NULL, addr);

	addr = efi_alloc_aligned_pages(4096, 0x6FFFFFFF, EFI_PAGE_SIZE);
	ut_asserteq_ptr(NULL, addr);

	align = 0x200;
	addr = efi_alloc_aligned_pages(4096, EFI_ACPI_RECLAIM_MEMORY, align);
	ut_assertnonnull(addr);
	ut_asserteq_64(0, (uintptr_t)addr & (align - 1));

	ret = efi_free_pages(map_to_sysmem(addr), 1);
	ut_asserteq_64(ret, EFI_SUCCESS);

	align = 0x400000;
	addr = efi_alloc_aligned_pages(4096, EFI_ACPI_RECLAIM_MEMORY, align);
	ut_assertnonnull(addr);
	ut_asserteq_64(0, (uintptr_t)addr & (align - 1));

	ret = efi_free_pages(map_to_sysmem(addr), 1);
	ut_asserteq_64(ret, EFI_SUCCESS);

	return 0;
}
LIB_TEST(lib_test_efi_alloc_aligned_pages, 0);

static int lib_test_efi_allocate_pages(struct unit_test_state *uts)
{
	efi_status_t ret;
	u64 memory;

	ret = efi_allocate_pages(EFI_ALLOCATE_ANY_PAGES,
				 EFI_ACPI_RECLAIM_MEMORY,
				 1, &memory);
	ut_asserteq_64(ret, EFI_SUCCESS);
	ut_asserteq_64(0, memory & EFI_PAGE_MASK);

	ret = efi_free_pages(memory, 1);
	ut_asserteq_64(ret, EFI_SUCCESS);

	return 0;
}
LIB_TEST(lib_test_efi_allocate_pages, 0);

/** Number of blocks to allocate, more than one arena holds */
#define NUM_BLOCKS	700

/**
 * pages_taken() - count the pages which the EFI memory map shows as in use
 *
 * Adjacent allocations of the same type merge into one descriptor, so the
 * number of descriptors says little. The pages they cover is what a
 * page-per-allocation pool allocator wastes.
 *
 * @pagesp: returns the number of pages which are not conventional memory
 * Return: 0 if OK, -ve on error
 */
static int pages_taken(u64 *pagesp)
{
	efi_uintn_t map_size = 0, desc_size;
	struct efi_mem_desc *map, *desc;
	u64 pages = 0;
	u32 version;
	uint i, count;

	if (efi_get_memory_map(&map_size, NULL, NULL, &desc_size, &version) !=
	    EFI_BUFFER_TOO_SMALL)
		return -EINVAL;

	/* allow for the descriptors which holding the map itself may add */
	map_size += 4 * desc_size;
	map = malloc(map_size);
	if (!map)
		return -ENOMEM;
	if (efi_get_memory_map(&map_size, map, NULL, &desc_size, &version) !=
	    EFI_SUCCESS) {
		free(map);
		return -EINVAL;
	}

	count = map_size / desc_size;
	for (i = 0; i < count; i++) {
		desc = (void *)map + i * desc_size;
		if (desc->type != EFI_CONVENTIONAL_MEMORY)
			pages += desc->num_pages;
	}
	free(map);
	*pagesp = pages;

	return 0;
}

/* Check that small allocations share pages instead of taking one each */
static int lib_test_efi_pool_small(struct unit_test_state *uts)
{
	void *buf[NUM_BLOCKS];
	u64 before, after;
	int i, j;

	ut_assertok(pages_taken(&before));

	for (i = 0; i < NUM_BLOCKS; i++) {
		ut_asserteq(EFI_SUCCESS,
			    efi_allocate_pool(EFI_LOADER_DATA, 40, &buf[i]));
		ut_assertnonnull(buf[i]);

		/* pool memory must stay aligned for DMA, as before */
		ut_asserteq(0, (uintptr_t)buf[i] & (ARCH_DMA_MINALIGN - 1));

		/* the block must not overlap one we already have */
		for (j = 0; j < i; j++)
			ut_assert(buf[i] != buf[j]);
		*(u32 *)buf[i] = i;
	}

	/*
	 * A page each would take NUM_BLOCKS pages for 40 bytes apiece. Sharing
	 * pages must do far better, with room for the arena's own rounding
	 */
	ut_assertok(pages_taken(&after));
	ut_assert(after - before < NUM_BLOCKS / 4);

	/* nothing may have been overwritten */
	for (i = 0; i < NUM_BLOCKS; i++)
		ut_asserteq(i, *(u32 *)buf[i]);

	for (i = 0; i < NUM_BLOCKS; i++)
		ut_asserteq(EFI_SUCCESS, efi_free_pool(buf[i]));

	/* freed blocks must come back, without taking more memory */
	ut_assertok(pages_taken(&before));
	for (i = 0; i < NUM_BLOCKS; i++)
		ut_asserteq(EFI_SUCCESS,
			    efi_allocate_pool(EFI_LOADER_DATA, 40, &buf[i]));
	ut_assertok(pages_taken(&after));
	ut_asserteq_64(before, after);

	for (i = 0; i < NUM_BLOCKS; i++)
		ut_asserteq(EFI_SUCCESS, efi_free_pool(buf[i]));

	return 0;
}
LIB_TEST(lib_test_efi_pool_small, 0);

/* Check freeing and reallocating a small block */
static int lib_test_efi_pool_free(struct unit_test_state *uts)
{
	void *buf, *other, *keep;

	ut_asserteq(EFI_SUCCESS,
		    efi_allocate_pool(EFI_LOADER_DATA, 32, &buf));
	memset(buf, 0x5a, 32);
	keep = buf;

	/* growing within the size class must keep the same block */
	ut_asserteq(EFI_SUCCESS, efi_realloc(&buf, 48));
	ut_asserteq_ptr(keep, buf);
	ut_asserteq(0x5a, *(u8 *)buf);

	/* growing past it must move the block and keep the data */
	ut_asserteq(EFI_SUCCESS, efi_realloc(&buf, 4096));
	ut_assert(buf != keep);
	ut_asserteq(0x5a, *(u8 *)buf);
	ut_asserteq(0x5a, *((u8 *)buf + 31));
	ut_asserteq(EFI_SUCCESS, efi_free_pool(buf));

	/* a second free of the same block must be refused */
	ut_asserteq(EFI_SUCCESS,
		    efi_allocate_pool(EFI_LOADER_DATA, 32, &buf));
	ut_asserteq(EFI_SUCCESS, efi_free_pool(buf));
	console_record_reset();
	ut_asserteq_64(EFI_INVALID_PARAMETER, efi_free_pool(buf));
	ut_assert_nextlinen("efi_free_pool_: illegal free");
	ut_assert_console_end();

	/* so must freeing something in the middle of a block */
	ut_asserteq(EFI_SUCCESS,
		    efi_allocate_pool(EFI_LOADER_DATA, 64, &other));
	console_record_reset();
	ut_asserteq_64(EFI_INVALID_PARAMETER,
		       efi_free_pool((char *)other + 8));
	ut_assert_nextlinen("efi_free_pool_: illegal free");
	ut_assert_console_end();
	ut_asserteq(EFI_SUCCESS, efi_free_pool(other));

	return 0;
}
LIB_TEST(lib_test_efi_pool_free, UTF_CONSOLE);
