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
#include <linux/stddef.h>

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
 * fill_memmap() - Write the emulated memory map into a descriptor array
 *
 * The addresses are the ones the firmware itself would see, which on sandbox
 * means pointers into the emulated RAM: efi_show_memmap() maps them back to
 * U-Boot addresses with map_to_sysmem().
 *
 * @desc: Array of at least ARRAY_SIZE(sandbox_regions) descriptors
 */
static void fill_memmap(struct efi_mem_desc *desc)
{
	uint i;

	for (i = 0; i < ARRAY_SIZE(sandbox_regions); i++, desc++) {
		const struct sandbox_efi_region *reg = &sandbox_regions[i];

		desc->type = reg->type;
		desc->physical_start = (ulong)map_sysmem(reg->start, reg->size);
		desc->virtual_start = desc->physical_start;
		desc->num_pages = reg->size >> EFI_PAGE_SHIFT;
		desc->attribute = reg->attribute;
	}
}

#ifdef CONFIG_EFI_CLIENT_SANDBOX_APP

/* key which the emulated firmware reports for its memory map */
#define SANDBOX_MAP_KEY		0x1234

/**
 * struct sandbox_image_dp - device path of the image the firmware loaded
 *
 * @dp: Media file-path node, as firmware provides for an image loaded from a
 *	filesystem
 * @name: Name of the image, as a UTF-16 string with its terminator
 * @end: End node, which every device path finishes with
 */
struct sandbox_image_dp {
	struct efi_device_path dp;
	u16 name[16];
	struct efi_device_path end;
} __packed;

static struct sandbox_image_dp sandbox_image_path = {
	.dp = {
		.type = DEVICE_PATH_TYPE_MEDIA_DEVICE,
		.sub_type = DEVICE_PATH_SUB_TYPE_FILE_PATH,
		.length = offsetof(struct sandbox_image_dp, end),
	},
	.name = u"sandbox-app.efi",
	.end = {
		.type = DEVICE_PATH_TYPE_END,
		.sub_type = DEVICE_PATH_SUB_TYPE_END,
		.length = sizeof(struct efi_device_path),
	},
};

static struct efi_loaded_image sandbox_image;
static struct efi_priv sandbox_priv;

struct efi_priv *efi_get_priv(void)
{
	return &sandbox_priv;
}

/**
 * sandbox_get_memory_map() - Report the emulated memory map
 *
 * This follows the two-call form the UEFI specification requires: a caller
 * with no room for the map is told how much it needs.
 *
 * @sizep: On entry, the size of @desc in bytes; on exit, the size of the map
 * @desc: Where to write the descriptors, if there is room for them
 * @keyp: Returns the key of this version of the map
 * @desc_sizep: Returns the size of one descriptor
 * @versionp: Returns the version of the descriptor format
 * Return: EFI_SUCCESS if OK, EFI_BUFFER_TOO_SMALL if @desc is too small
 */
static efi_status_t EFIAPI sandbox_get_memory_map(efi_uintn_t *sizep,
						  struct efi_mem_desc *desc,
						  efi_uintn_t *keyp,
						  efi_uintn_t *desc_sizep,
						  u32 *versionp)
{
	efi_uintn_t size;

	size = ARRAY_SIZE(sandbox_regions) * sizeof(struct efi_mem_desc);
	*keyp = SANDBOX_MAP_KEY;
	*desc_sizep = sizeof(struct efi_mem_desc);
	*versionp = EFI_MEM_DESC_VERSION;
	if (*sizep < size) {
		*sizep = size;
		return EFI_BUFFER_TOO_SMALL;
	}
	*sizep = size;
	fill_memmap(desc);

	return EFI_SUCCESS;
}

static struct efi_boot_services sandbox_boot = {
	.hdr = {
		.signature = EFI_BOOT_SERVICES_SIGNATURE,
		.revision = EFI_SPECIFICATION_VERSION,
		.headersize = sizeof(struct efi_table_hdr),
	},
	.get_memory_map = sandbox_get_memory_map,
};

/**
 * sandbox_efi_setup() - Build the state which firmware passes to an app
 *
 * Return: 0 if OK, -ENOMEM if out of memory
 */
static int sandbox_efi_setup(void)
{
	struct efi_priv *priv = &sandbox_priv;
	struct efi_system_table *systab;

	systab = build_sys_table();
	if (!systab)
		return -ENOMEM;
	systab->boottime = &sandbox_boot;

	sandbox_image.system_table = systab;
	sandbox_image.file_path = &sandbox_image_path.dp;

	priv->sys_table = systab;
	priv->boot = systab->boottime;
	priv->loaded_image = &sandbox_image;

	return 0;
}

#else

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
	fill_memmap(map->desc);
	ptr += hdr->link;

	add_entry(ptr, EFIET_END, NULL, 0);
	gd->arch.table = map_to_sysmem(info);

	return 0;
}

/**
 * sandbox_efi_setup() - Build the table which firmware leaves for a payload
 *
 * Return: 0 if OK, -ENOMEM if out of memory
 */
static int sandbox_efi_setup(void)
{
	return build_info_table();
}

#endif /* CONFIG_EFI_CLIENT_SANDBOX_APP */

static int efi_sandbox_init(void)
{
	int ret;

	ret = sandbox_efi_setup();
	if (ret) {
		/*
		 * Leave the client without its tables, so that the command
		 * reports that there is nothing to read. Failing here would
		 * hang the board.
		 */
		log_warning("Cannot set up the emulated EFI client (err=%dE)\n",
			    ret);
	}

	return 0;
}
EVENT_SPY_SIMPLE(EVT_LAST_STAGE_INIT, efi_sandbox_init);
