// SPDX-License-Identifier: GPL-2.0+
/*
 * Tests for the zboot command
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

#include <command.h>
#include <malloc.h>
#include <test/cmd.h>
#include <test/ut.h>
#include <asm/bootparam.h>
#include <asm/zimage.h>

/* values written into the synthetic setup header, all made up */
#define SETUP_SECTS	0x10
#define ROOT_FLAGS	0x1
#define SYS_SIZE	0x1000
#define VID_MODE	0xffff
#define ROOT_DEV	0x800
#define JUMP		0x66eb
#define VERSION		0x215
#define TYPE_OF_LOADER	0x80
#define CODE32_START	0x100000
#define MIN_ALIGNMENT	0x15
#define XLOAD_FLAGS	(XLF_KERNEL_64 | XLF_CAN_BE_LOADED_ABOVE_4G)
#define CMDLINE_SIZE	0x7ff
#define INIT_SIZE	0x800000

/**
 * alloc_params() - Build a plausible set of boot parameters
 *
 * Everything the command can show is set to a distinct value, so that the dump
 * shows a field moving if it is ever read from the wrong offset.
 *
 * Return: allocated boot parameters, or NULL if out of memory
 */
static struct boot_params *alloc_params(void)
{
	struct boot_params *params;
	struct setup_header *hdr;

	params = calloc(1, sizeof(*params));
	if (!params)
		return NULL;

	hdr = &params->hdr;
	hdr->setup_sects = SETUP_SECTS;
	hdr->root_flags = ROOT_FLAGS;
	hdr->syssize = SYS_SIZE;
	hdr->vid_mode = VID_MODE;
	hdr->root_dev = ROOT_DEV;
	hdr->boot_flag = KERNEL_MAGIC;
	hdr->jump = JUMP;
	hdr->header = KERNEL_V2_MAGIC;
	hdr->version = VERSION;
	hdr->type_of_loader = TYPE_OF_LOADER;
	hdr->loadflags = BIG_KERNEL_FLAG;
	hdr->code32_start = CODE32_START;
	hdr->relocatable_kernel = 1;
	hdr->min_alignment = MIN_ALIGNMENT;
	hdr->xloadflags = XLOAD_FLAGS;
	hdr->cmdline_size = CMDLINE_SIZE;
	hdr->init_size = INIT_SIZE;

	return params;
}

/* Check the dump of a set of boot parameters */
static int cmd_test_zboot_base(struct unit_test_state *uts)
{
	struct boot_params *params;

	params = alloc_params();
	ut_assertnonnull(params);

	/* clear any state left by an earlier test or command */
	ut_assertok(run_command("zboot start 0", 0));
	ut_assert_console_end();

	ut_assertok(run_commandf("zboot dump %lx", (ulong)params));
	ut_assert_nextlinen("Setup located at ");
	ut_assert_nextline_empty();
	ut_assert_nextline("ACPI RSDP addr      : 0");
	ut_assert_nextline("E820: 0 entries");
	ut_assert_nextline("Setup sectors       : 10");
	ut_assert_nextline("Root flags          : 1");
	ut_assert_nextline("Sys size            : 1000");
	ut_assert_nextline("RAM size            : 0");
	ut_assert_nextline("Video mode          : ffff");
	ut_assert_nextline("Root dev            : 800");
	ut_assert_nextline("Boot flag           : aa55");
	ut_assert_nextline("Jump                : 66eb");
	ut_assert_nextline("Header              : 53726448");
	ut_assert_nextline("                      Kernel V2");
	ut_assert_nextline("Version             : 215");
	ut_assert_nextline("Real mode switch    : 0");
	ut_assert_nextline("Start sys seg       : 0");
	ut_assert_nextline("Kernel version      : 0");
	ut_assert_nextline("Type of loader      : 80");
	ut_assert_nextline("                      U-Boot, version 0");
	ut_assert_nextline("Load flags          : 1");
	ut_assert_nextline("                    : loaded-high");
	ut_assert_nextline("Setup move size     : 0");
	ut_assert_nextline("Code32 start        : 100000");
	ut_assert_nextline("Ramdisk image       : 0");
	ut_assert_nextline("Ramdisk size        : 0");
	ut_assert_nextline("Bootsect kludge     : 0");
	ut_assert_nextline("Heap end ptr        : 0");
	ut_assert_nextline("Ext loader ver      : 0");
	ut_assert_nextline("Ext loader type     : 0");
	ut_assert_nextline("Command line ptr    : 0");
	ut_assert_nextline("Initrd addr max     : 0");
	ut_assert_nextline("Kernel alignment    : 0");
	ut_assert_nextline("Relocatable kernel  : 1");
	ut_assert_nextline("Min alignment       : 15");
	ut_assert_nextline("                    : 200000");
	ut_assert_nextline("Xload flags         : 3");
	ut_assert_nextline("                    : 64-bit-entry can-load-above-4gb");
	ut_assert_nextline("Cmdline size        : 7ff");
	ut_assert_nextline("Hardware subarch    : 0");
	ut_assert_nextline("HW subarch data     : 0");
	ut_assert_nextline("Payload offset      : 0");
	ut_assert_nextline("Payload length      : 0");
	ut_assert_nextline("Setup data          : 0");
	ut_assert_nextline("Pref address        : 0");
	ut_assert_nextline("Init size           : 800000");
	ut_assert_nextline("Handover offset     : 0");
	ut_assert_nextline("Kernel info offset  : 0");
	ut_assert_console_end();

	/* leave nothing behind for the next test */
	ut_assertok(run_command("zboot start 0", 0));
	ut_assert_console_end();
	free(params);

	return 0;
}
CMD_TEST(cmd_test_zboot_base, UTF_CONSOLE);

/* Check that start records its arguments and info shows them */
static int cmd_test_zboot_info(struct unit_test_state *uts)
{
	struct boot_params *params;

	params = alloc_params();
	ut_assertnonnull(params);

	/* with no setup address the kernel has not been loaded yet */
	ut_assertok(run_command("zboot start 1000000 20000 2000000 30000", 0));
	ut_assert_console_end();
	ut_assertok(run_command("zboot info", 0));
	ut_assert_nextline("Kernel loaded at 00000000, setup_base=0000000000000000");
	ut_assert_console_end();

	/*
	 * with one, the kernel is taken to be at the address given first, since
	 * the image has already been unpacked
	 */
	ut_assertok(run_commandf("zboot start 1000000 20000 0 0 %lx",
				 (ulong)params));
	ut_assert_console_end();
	ut_assertok(run_command("zboot info", 0));
	ut_assert_nextlinen("Kernel loaded at 01000000, setup_base=");
	ut_assert_console_end();

	ut_assertok(run_command("zboot start 0", 0));
	ut_assert_console_end();
	free(params);

	return 0;
}
CMD_TEST(cmd_test_zboot_info, UTF_CONSOLE);

static int check_usage(struct unit_test_state *uts)
{
	ut_assert_nextline("zboot - Boot bzImage");
	ut_assert_nextline_empty();
	if (IS_ENABLED(CONFIG_SYS_LONGHELP)) {
		ut_assert_nextline("Usage:");
		ut_assert_skip_to_line(
			"\tdump [addr]    - dump info (optional address of boot params)");
	}
	ut_assert_console_end();

	return 0;
}

/* Check the error paths */
static int cmd_test_zboot_error(struct unit_test_state *uts)
{
	struct boot_params *params;

	params = calloc(1, sizeof(*params));
	ut_assertnonnull(params);

	ut_assertok(run_command("zboot start 0", 0));
	ut_assert_console_end();

	/* setup before load has nothing to set up */
	ut_asserteq(1, run_command("zboot setup", 0));
	ut_assert_nextline("base is not set: use 'zboot load' first");
	ut_assert_console_end();

	/* nor has dump anything to show */
	ut_asserteq(1, run_command("zboot dump", 0));
	ut_assert_nextline("No zboot setup_base");
	ut_assert_console_end();

	/* an image with no boot flag is refused */
	ut_assertok(run_commandf("zboot start %lx", (ulong)params));
	ut_assert_console_end();
	ut_asserteq(1, run_command("zboot load", 0));
	ut_assert_nextline(
		"Error: Invalid Boot Flag (found 0x0000, expected 0xaa55)");
	ut_assert_nextline("## Kernel loading failed ...");
	ut_assert_console_end();

	/* a sub-command which is none of the six */
	ut_asserteq(1, run_command("zboot wibble", 0));
	ut_assertok(check_usage(uts));

	/* no sub-command takes an option, refused only with CMD_ARG_CHECK */
	if (IS_ENABLED(CONFIG_CMD_ARG_CHECK)) {
		ut_asserteq(1, run_command("zboot dump -x", 0));
		ut_assertok(check_usage(uts));
	}

	ut_assertok(run_command("zboot start 0", 0));
	ut_assert_console_end();
	free(params);

	return 0;
}
CMD_TEST(cmd_test_zboot_error, UTF_CONSOLE);
