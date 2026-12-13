// SPDX-License-Identifier: GPL-2.0+
/*
 * An emulated EFI client, for sandbox
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

#define LOG_CATEGORY	LOGC_EFI

#include <efi.h>
#include <efi_api.h>
#include <efi_stub.h>
#include <event.h>
#include <log.h>
#include <malloc.h>
#include <mapmem.h>
#include <asm/global_data.h>
#include <linux/sizes.h>

DECLARE_GLOBAL_DATA_PTR;

/* attributes of ordinary memory, as reported by most firmware */
#define MEM_CACHED	(EFI_MEMORY_UC | EFI_MEMORY_WC | EFI_MEMORY_WT | \
			 EFI_MEMORY_WB)

/**
 * struct sandbox_efi_region - a region of the emulated memory map
 *
 * @type: EFI memory type (enum efi_memory_type)
 * @start: Start address, as a U-Boot address
 * @size: Size of the region in bytes
 * @attribute: EFI memory attributes (EFI_MEMORY_...)
 */
struct sandbox_efi_region {
	u32 type;
	ulong start;
	ulong size;
	u64 attribute;
};

/*
 * The memory map which the emulated firmware reports. It covers the first
 * 16MB of sandbox's RAM and is laid out like the map of a real machine, with
 * the firmware's own code and data either side of the region the payload is
 * loaded into.
 */
static const struct sandbox_efi_region sandbox_regions[] = {
	{ EFI_BOOT_SERVICES_CODE, 0, SZ_1M, MEM_CACHED },
	{ EFI_CONVENTIONAL_MEMORY, SZ_1M, SZ_4M, MEM_CACHED },
	{ EFI_LOADER_CODE, SZ_1M + SZ_4M, SZ_2M, MEM_CACHED },
	{ EFI_LOADER_DATA, SZ_1M + SZ_4M + SZ_2M, SZ_2M, MEM_CACHED },
	{ EFI_ACPI_RECLAIM_MEMORY, SZ_8M + SZ_1M, SZ_1M, MEM_CACHED },
	{ EFI_ACPI_MEMORY_NVS, SZ_8M + SZ_2M, SZ_1M, MEM_CACHED },
	{ EFI_RUNTIME_SERVICES_CODE, SZ_8M + SZ_2M + SZ_1M, SZ_1M,
	  MEM_CACHED | EFI_MEMORY_RUNTIME },
	{ EFI_RUNTIME_SERVICES_DATA, SZ_8M + SZ_4M, SZ_1M,
	  MEM_CACHED | EFI_MEMORY_RUNTIME },
	{ EFI_RESERVED_MEMORY_TYPE, SZ_8M + SZ_4M + SZ_1M, SZ_1M, MEM_CACHED },
	{ EFI_CONVENTIONAL_MEMORY, SZ_8M + SZ_4M + SZ_2M, SZ_2M, MEM_CACHED },
};

/**
 * struct sandbox_efi_table - a configuration table which the firmware provides
 *
 * @guid: GUID of the table
 * @addr: Address of the table in the firmware's memory. Nothing reads the
 *	table itself, so this is a plausible address rather than a real one
 */
struct sandbox_efi_table {
	efi_guid_t guid;
	ulong addr;
};

static const struct sandbox_efi_table sandbox_tables[] = {
	{ EFI_ACPI_TABLE_GUID, 0x0f010000 },
	{ SMBIOS3_TABLE_GUID, 0x0f020000 },
	{ EFI_FDT_GUID, 0x0f030000 },
};

/**
 * build_sys_table() - Build the system table and its configuration tables
 *
 * Return: pointer to the new system table, or NULL if out of memory
 */
static struct efi_system_table *build_sys_table(void)
{
	struct efi_configuration_table *tab;
	struct efi_system_table *systab;
	uint i;

	systab = calloc(1, sizeof(*systab) +
			ARRAY_SIZE(sandbox_tables) * sizeof(*tab));
	if (!systab)
		return NULL;

	tab = (struct efi_configuration_table *)(systab + 1);
	systab->hdr.signature = EFI_SYSTEM_TABLE_SIGNATURE;
	systab->hdr.revision = EFI_SPECIFICATION_VERSION;
	systab->hdr.headersize = sizeof(systab->hdr);
	systab->fw_revision = 1;
	systab->nr_tables = ARRAY_SIZE(sandbox_tables);
	systab->tables = tab;
	for (i = 0; i < ARRAY_SIZE(sandbox_tables); i++) {
		tab[i].guid = sandbox_tables[i].guid;
		tab[i].table = nomap_sysmem(sandbox_tables[i].addr, 0);
	}

	return systab;
}

/**
 * add_entry() - Add an entry to the information table
 *
 * @ptr: Where to write the entry
 * @type: Type of the entry
 * @data: Data to write after the entry header
 * @size: Size of the data in bytes
 * Return: pointer to where the next entry goes
 */
static void *add_entry(void *ptr, enum efi_entry_t type, const void *data,
		       int size)
{
	struct efi_entry_hdr *hdr = ptr;

	hdr->type = type;
	hdr->size = size;
	hdr->addr = 0;
	hdr->link = ALIGN(sizeof(*hdr) + size, 16);
	memcpy(hdr + 1, data, size);

	return ptr + hdr->link;
}

/**
 * build_info_table() - Build the table which the EFI stub normally leaves
 *
 * This holds the system table and the memory map, as the stub's table does.
 * The addresses in the memory map are the ones the firmware itself would see,
 * which on sandbox means pointers into the emulated RAM: efi_show_memmap()
 * maps them back to U-Boot addresses with map_to_sysmem().
 *
 * Return: 0 if OK, -ENOMEM if out of memory
 */
static int build_info_table(void)
{
	struct efi_entry_systable systable;
	struct efi_system_table *systab;
	struct efi_entry_memmap *map;
	struct efi_entry_hdr *hdr;
	struct efi_info_hdr *info;
	int memmap_size, size;
	void *ptr;
	uint i;

	systab = build_sys_table();
	if (!systab)
		return -ENOMEM;

	memmap_size = sizeof(*map) +
		ARRAY_SIZE(sandbox_regions) * sizeof(struct efi_mem_desc);
	size = sizeof(*info) +
		ALIGN(sizeof(*hdr) + sizeof(systable), 16) +
		ALIGN(sizeof(*hdr) + memmap_size, 16) +
		ALIGN(sizeof(*hdr), 16);
	info = calloc(1, size);
	if (!info) {
		free(systab);
		return -ENOMEM;
	}

	info->version = EFI_TABLE_VERSION;
	info->hdr_size = sizeof(*info);
	info->total_size = size;
	ptr = info + 1;

	systable.sys_table = map_to_sysmem(systab);
	ptr = add_entry(ptr, EFIET_SYS_TABLE, &systable, sizeof(systable));

	hdr = ptr;
	hdr->type = EFIET_MEMORY_MAP;
	hdr->size = memmap_size;
	hdr->link = ALIGN(sizeof(*hdr) + memmap_size, 16);
	map = (struct efi_entry_memmap *)(hdr + 1);
	map->version = EFI_MEM_DESC_VERSION;
	map->desc_size = sizeof(struct efi_mem_desc);
	for (i = 0; i < ARRAY_SIZE(sandbox_regions); i++) {
		const struct sandbox_efi_region *reg = &sandbox_regions[i];
		struct efi_mem_desc *desc = &map->desc[i];

		desc->type = reg->type;
		desc->physical_start = (ulong)map_sysmem(reg->start,
							 reg->size);
		desc->virtual_start = desc->physical_start;
		desc->num_pages = reg->size >> EFI_PAGE_SHIFT;
		desc->attribute = reg->attribute;
	}
	ptr += hdr->link;

	add_entry(ptr, EFIET_END, NULL, 0);
	gd->arch.table = map_to_sysmem(info);

	return 0;
}

static int efi_sandbox_init(void)
{
	int ret;

	ret = build_info_table();
	if (ret) {
		/*
		 * Leave gd->arch.table alone, so that efi_info_get() reports
		 * that there is no table. Failing here would hang the board.
		 */
		log_warning("Cannot build EFI information table (err=%dE)\n",
			    ret);
	}

	return 0;
}
EVENT_SPY_SIMPLE(EVT_LAST_STAGE_INIT, efi_sandbox_init);
