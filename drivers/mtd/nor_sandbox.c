// SPDX-License-Identifier: GPL-2.0+
/*
 * Emulated parallel NOR flash for sandbox
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

#include <flash.h>
#include <malloc.h>
#include <mapmem.h>
#include <stdio.h>
#include <linux/sizes.h>
#include <linux/string.h>

/* number of erase sectors in the emulated bank */
#define NOR_SANDBOX_SECTS	4

/* size of each erase sector */
#define NOR_SANDBOX_SECT_SIZE	SZ_64K

/* total size of the emulated bank */
#define NOR_SANDBOX_SIZE	(NOR_SANDBOX_SECTS * NOR_SANDBOX_SECT_SIZE)

/*
 * flash_init() does not run in a library build, so the banks must look empty
 * from the start: addr2info() takes a zeroed bank for a real one covering
 * every address, which stops the cp command writing to ordinary memory.
 */
flash_info_t flash_info[CONFIG_SYS_MAX_FLASH_BANKS] = {
	[0 ... CONFIG_SYS_MAX_FLASH_BANKS - 1] = { .flash_id = FLASH_UNKNOWN },
};

unsigned long flash_init(void)
{
	flash_info_t *info = &flash_info[0];
	ulong base;
	void *buf;
	int i;

	buf = memalign(NOR_SANDBOX_SECT_SIZE, NOR_SANDBOX_SIZE);
	if (!buf)
		return 0;

	/* an erased NOR device reads as all ones */
	memset(buf, 0xff, NOR_SANDBOX_SIZE);
	base = map_to_sysmem(buf);

	info->flash_id = FLASH_SANDBOX;
	info->size = NOR_SANDBOX_SIZE;
	info->sector_count = NOR_SANDBOX_SECTS;
	info->portwidth = FLASH_CFI_16BIT;
	info->chipwidth = FLASH_CFI_BY16;
	info->name = "sandbox NOR flash";
	for (i = 0; i < NOR_SANDBOX_SECTS; i++)
		info->start[i] = base + i * NOR_SANDBOX_SECT_SIZE;

	return info->size;
}

void flash_print_info(flash_info_t *info)
{
	int i;

	if (info->flash_id != FLASH_SANDBOX) {
		puts("missing or unknown FLASH type\n");
		return;
	}
	printf("%s\n", info->name);
	printf("  Size: %ld KB in %d Sectors\n", info->size >> 10,
	       info->sector_count);

	puts("  Sector Start Addresses:");
	for (i = 0; i < info->sector_count; i++) {
		if (!(i % 5))
			puts("\n   ");
		printf(" %08lX%s", info->start[i],
		       info->protect[i] ? " (RO)" : "     ");
	}
	putc('\n');
}

int flash_erase(flash_info_t *info, int s_first, int s_last)
{
	int prot, sect;

	if (info->flash_id != FLASH_SANDBOX) {
		puts("Can't erase unknown flash type - aborted\n");
		return FL_ERR_INVAL;
	}
	if (s_first < 0 || s_first > s_last) {
		puts("- no sectors to erase\n");
		return FL_ERR_INVAL;
	}

	prot = 0;
	for (sect = s_first; sect <= s_last; sect++) {
		if (info->protect[sect])
			prot++;
	}
	if (prot)
		printf("- Warning: %d protected sectors will not be erased!\n",
		       prot);
	else
		putc('\n');

	for (sect = s_first; sect <= s_last; sect++) {
		void *ptr;

		if (info->protect[sect])
			continue;
		ptr = map_sysmem(info->start[sect], NOR_SANDBOX_SECT_SIZE);
		memset(ptr, 0xff, NOR_SANDBOX_SECT_SIZE);
		unmap_sysmem(ptr);
		putc('.');
	}
	puts(" done\n");

	return FL_ERR_OK;
}

int write_buff(flash_info_t *info, uchar *src, ulong addr, ulong cnt)
{
	uchar *ptr;
	ulong i;

	if (addr < info->start[0] ||
	    addr + cnt > info->start[0] + info->size)
		return FL_ERR_INVAL;

	ptr = map_sysmem(addr, cnt);

	/* a NOR device can only clear bits, so refuse to set any */
	for (i = 0; i < cnt; i++) {
		if ((ptr[i] & src[i]) != src[i]) {
			unmap_sysmem(ptr);
			return FL_ERR_NOT_ERASED;
		}
	}
	memcpy(ptr, src, cnt);
	unmap_sysmem(ptr);

	return FL_ERR_OK;
}
