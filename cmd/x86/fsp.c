// SPDX-License-Identifier: GPL-2.0+
/*
 * Copyright (C) 2014-2015, Bin Meng <bmeng.cn@gmail.com>
 */

#include <command.h>
#include <getopt.h>
#include <asm/fsp/fsp_support.h>
#include <asm/global_data.h>

DECLARE_GLOBAL_DATA_PTR;

/**
 * fsp_hdr_has() - Check that the header is long enough to hold a field
 *
 * The information header grows with each FSP specification revision, so the
 * fields at its end are present only where its own hdr_len reaches the end of
 * them. Reading one which the header does not declare gives whatever follows
 * the header in the blob.
 *
 * @_hdr: FSP information header
 * @_field: Field to look for
 * Return: true if the header holds @_field
 */
#define fsp_hdr_has(_hdr, _field) \
	((_hdr)->hdr_len >= offsetof(struct fsp_header, _field) + \
	 sizeof((_hdr)->_field))

static int do_hdr(struct getopt_state *gs)
{
	struct fsp_header *hdr;
	u32 img_addr;
	char *sign;
	uint addr;
	int i;

#ifdef CONFIG_FSP_VERSION2
	/*
	 * Only FSP-S is displayed. FSP-M was used in SPL but may not still be
	 * around, and we didn't keep a pointer to it.
	 */
	hdr = gd->arch.fsp_s_hdr;
#else
	hdr = fsp_find_header();
#endif
	if (!hdr || hdr->sign != EFI_FSPH_SIGNATURE) {
		printf("No FSP header at 0x%lx\n", (ulong)hdr);
		return CMD_RET_FAILURE;
	}

	img_addr = hdr->img_base;
#ifdef CONFIG_FSP_VERSION2
	addr = img_addr;
#else
	addr = CONFIG_FSP_ADDR;
#endif
	sign = (char *)&hdr->sign;

	printf("FSP    : binary %08x, header %08x\n", addr, (int)hdr);
	printf("Header : sign ");
	for (i = 0; i < sizeof(hdr->sign); i++)
		printf("%c", *sign++);
	printf(", size %x, rev %d\n", hdr->hdr_len, hdr->hdr_rev);
	printf("Image  : rev ");
	if (hdr->hdr_rev == FSP_HEADER_REVISION_1) {
		printf("%d.%d",
		       (hdr->img_rev >> 8) & 0xff, hdr->img_rev & 0xff);
	} else {
		printf("%d.%d.%d.%d",
		       (hdr->img_rev >> 24) & 0xff, (hdr->img_rev >> 16) & 0xff,
		       (hdr->img_rev >> 8) & 0xff, hdr->img_rev & 0xff);
	}
	printf(", id ");
	for (i = 0; i < ARRAY_SIZE(hdr->img_id); i++)
		printf("%c", hdr->img_id[i]);
	printf(", addr %08x, size %x\n", img_addr, hdr->img_size);
	if (hdr->hdr_rev >= FSP_HEADER_REVISION_1) {
		printf("GFX    :%ssupported\n",
		       hdr->img_attr & FSP_ATTR_GRAPHICS_SUPPORT ? " " : " un");
	}
	printf("VPD    : addr %08x, size %x\n",
	       hdr->cfg_region_off + img_addr, hdr->cfg_region_size);
	if (hdr->hdr_rev <= FSP_HEADER_REVISION_2)
		printf("\nNumber of APIs Supported : %d\n", hdr->api_num);
	if (fsp_hdr_has(hdr, fsp_tempram_init) && hdr->fsp_tempram_init)
		printf("\tTempRamInit : %08x\n",
		       hdr->fsp_tempram_init + img_addr);
	if (fsp_hdr_has(hdr, fsp_init) && hdr->fsp_init)
		printf("\tFspInit     : %08x\n", hdr->fsp_init + img_addr);
	if (fsp_hdr_has(hdr, fsp_notify) && hdr->fsp_notify)
		printf("\tFspNotify   : %08x\n", hdr->fsp_notify + img_addr);
	if (hdr->hdr_rev >= FSP_HEADER_REVISION_1) {
		if (fsp_hdr_has(hdr, fsp_mem_init) && hdr->fsp_mem_init)
			printf("\tMemoryInit  : %08x\n",
			       hdr->fsp_mem_init + img_addr);
		if (fsp_hdr_has(hdr, fsp_tempram_exit) && hdr->fsp_tempram_exit)
			printf("\tTempRamExit : %08x\n",
			       hdr->fsp_tempram_exit + img_addr);
		if (fsp_hdr_has(hdr, fsp_silicon_init) && hdr->fsp_silicon_init)
			printf("\tSiliconInit : %08x\n",
			       hdr->fsp_silicon_init + img_addr);
	}

	return 0;
}

static struct cmd_tbl fsp_commands[] = {
	U_BOOT_CMD_MKENT_NOOPTS(hdr, 0, 1, do_hdr, "", ""),
};

static int do_fsp(struct getopt_state *gs)
{
	int argc = gs->argc;
	char *const *argv = gs->argv;
	struct cmd_tbl *fsp_cmd;
	int ret;

	if (argc < 2)
		return CMD_RET_USAGE;
	fsp_cmd = find_cmd_tbl(argv[1], fsp_commands, ARRAY_SIZE(fsp_commands));
	if (!fsp_cmd || argc - 2 > fsp_cmd->maxargs)
		return CMD_RET_USAGE;

	ret = cmd_invoke(fsp_cmd, gs->cmd_flag, argc - 1, argv + 1);

	return cmd_process_error(fsp_cmd, ret);
}

U_BOOT_CMD_NOOPTS(
	fsp,	2,	1,	do_fsp,
	"Show Intel Firmware Support Package (FSP) related information",
	"hdr - Print FSP header information"
);
